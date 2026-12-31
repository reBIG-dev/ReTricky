#include "mod_finder.h"

#include "retricky/modding/json.h"
#include "retricky/modding/mod_texts.h"
#include "retricky/modding/ui_mods.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <system_error>
#include <utility>

namespace retricky::launcher {

namespace {

using mod_texts::inSmallLetters;
using mod_texts::utf8;
using ui_mods::isInside;

constexpr std::uintmax_t kLargestText = std::uintmax_t{16} << 20;

std::string readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// What a mod says about itself in its JSON file.
struct Description {
    std::optional<json::Value> values;
    std::string problem;
};

Description readDescription(const std::filesystem::path& folder, const std::string& name) {
    const std::filesystem::path path = folder / name;
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error) || !isInside(path, folder)) {
        return {std::nullopt, "There is no " + name + " in its folder."};
    }
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    if (error || size > kLargestText) {
        return {std::nullopt, "Its " + name + " is too large."};
    }

    std::optional<json::Value> values = json::parse(readFile(path));
    if (!values || values->kind != json::Value::Kind::kObject) {
        return {std::nullopt, "Its " + name + " is damaged."};
    }
    return {std::move(values), ""};
}

std::string textOf(const json::Value& values, std::string_view name) {
    return mod_texts::toUtf8(mod_texts::toGameLetters(values.textOf(name)));
}

// Such as "v1.2".
std::string versionOf(const json::Value& values) {
    std::string text = textOf(values, "version");
    if (!text.empty() && text.front() >= '0' && text.front() <= '9') {
        text.insert(0, "v");
    }
    return text;
}

// Such as "v1.2 by TeamTricky".
std::string versionAndAuthor(const json::Value& values) {
    std::string text = versionOf(values);
    const std::string author = textOf(values, "author");
    if (!author.empty() && author != "Unknown") {
        text += (text.empty() ? "by " : " by ") + author;
    }
    return text;
}

// The picture of the mod: the one it names, or preview.png.
std::string pictureOf(const std::filesystem::path& folder, const json::Value& values) {
    for (const std::string& name :
         {values.textOf("titleImage"), values.textOf("preview"), std::string("preview.png")}) {
        if (name.empty()) {
            continue;
        }
        // Whatever the mod names, only a file in its own folder is read.
        const std::filesystem::path path = folder / std::u8string(name.begin(), name.end());
        std::error_code error;
        if (std::filesystem::is_regular_file(path, error) && isInside(path, folder)) {
            return utf8(path.lexically_relative(folder).generic_u8string());
        }
    }
    return "";
}

bool hasPictures(const json::Value& values) {
    return !values.listOf("items").empty() || !values.listOf("files").empty();
}

// A map's archive starts like this, as the map converter makes it.
std::string problemOfMap(const std::filesystem::path& folder) {
    const std::filesystem::path path = folder / "custom.big";
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) {
        return "There is no custom.big in its folder.";
    }

    constexpr std::size_t kNameAt = 12;
    constexpr std::string_view kName = "data/models/custom";
    std::string start(kNameAt + kName.size(), '\0');
    std::ifstream file(path, std::ios::binary);
    file.read(start.data(), static_cast<std::streamsize>(start.size()));
    const bool isMap = file && start.starts_with("\xC0\xFB") && start.ends_with(kName);
    return isMap ? "" : "Its custom.big is damaged, or not a map for ReTricky.";
}

FoundMod readMod(const std::filesystem::path& folder, ModCategory category) {
    FoundMod mod;
    mod.name = utf8(folder.filename());
    mod.title = mod.name;
    if (!isInside(folder, folder.parent_path())) {
        mod.problem = "It is a link to another place.";
        return mod;
    }

    if (category == ModCategory::kMusic) {
        std::error_code error;
        mod.problem = std::filesystem::is_empty(folder, error) ? "Its folder is empty." : "";
        return mod;
    }

    const bool isMap = category == ModCategory::kMaps;
    const Description description =
        readDescription(folder, isMap ? "Slopesmith.json" : "texture.json");
    if (description.values) {
        const json::Value& values = *description.values;
        for (const char* name : {"title", "level"}) {
            if (const std::string title = textOf(values, name); !title.empty()) {
                mod.title = title;
                break;
            }
        }
        mod.details = versionAndAuthor(values);
        if (const std::string picture = pictureOf(folder, values); !picture.empty()) {
            mod.picture = std::string(modFolderName(category)) + "/" + mod.name + "/" + picture;
        }
    }

    if (isMap) {
        mod.problem = problemOfMap(folder); // It works without a description.
    } else if (!description.values) {
        mod.problem = description.problem;
    } else if (!hasPictures(*description.values)) {
        mod.problem = "Its texture.json names no pictures.";
    }
    return mod;
}

} // namespace

AboutFolder aboutFolder(const std::filesystem::path& folder) {
    const Description description = readDescription(folder, "texture.json");
    const json::Value values = description.values.value_or(json::Value{});
    return {versionOf(values), pictureOf(folder, values)};
}

bool namesPictures(const std::filesystem::path& folder) {
    const Description description = readDescription(folder, "texture.json");
    return description.values && hasPictures(*description.values);
}

std::vector<FoundMod> findMods(const std::filesystem::path& mods, ModCategory category) {
    std::vector<FoundMod> found;
    std::error_code error;
    std::filesystem::directory_iterator folders(mods / modFolderName(category), error);
    for (; !error && folders != std::filesystem::directory_iterator(); folders.increment(error)) {
        const std::string name = utf8(folders->path().filename());
        std::error_code ignored;
        if (!folders->is_directory(ignored) || name.empty() || name.starts_with(".")) {
            continue;
        }
        const bool isOther = category == ModCategory::kUi &&
                             std::ranges::find(ui_mods::kOtherFolders, inSmallLetters(name)) !=
                                 ui_mods::kOtherFolders.end();
        if (!isOther) {
            found.push_back(readMod(folders->path(), category));
        }
    }

    std::ranges::sort(found, {}, [](const FoundMod& mod) {
        return std::pair(inSmallLetters(mod.title), mod.name);
    });
    return found;
}

} // namespace retricky::launcher
