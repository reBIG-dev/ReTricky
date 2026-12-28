// See custom_texture_packages.h.

#include "retricky/modding/custom_texture_packages.h"

#include "retricky/modding/json.h"
#include "retricky/modding/mod_texts.h"

#include "retricky/core/log.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

namespace custom_texture_packages {
namespace {

constexpr std::array<std::string_view, kRiders> kRiderNames = {
    "eddie", "kaori", "luther", "mac",    "moby",  "zoe",
    "jp",    "elise", "psymon", "seeiah", "brodi", "marisol"};

void warn(const std::string& text) {
    retricky::core::logWarning("custom-textures", text);
}

std::optional<Kind> kindNamed(std::string_view name) {
    constexpr std::pair<std::string_view, Kind> kKinds[] = {
        {"skin", Kind::kOutfit}, {"board", Kind::kBoard}, {"ui", Kind::kMenus}};
    for (const auto& [known, kind] : kKinds) {
        if (mod_texts::isSame(name, known)) {
            return kind;
        }
    }
    return std::nullopt;
}

// A package can only name a file of its own.
bool isInFolder(std::string_view name) {
    return !name.empty() && name.find_first_of("\\/:") == std::string_view::npos &&
           name.find("..") == std::string_view::npos;
}

Picture readPicture(const json::Value& written) {
    Picture picture;
    picture.index = written.numberOf("index", -1);
    picture.gameWidth = static_cast<std::uint32_t>(std::max(written.numberOf("gameWidth", 0), 0));
    picture.gameHeight = static_cast<std::uint32_t>(std::max(written.numberOf("gameHeight", 0), 0));

    for (const json::Value& key : written.listOf("keys")) {
        const char* end = key.text.data() + key.text.size();
        std::uint64_t hash = 0;
        const auto result = std::from_chars(key.text.data(), end, hash, 16);
        if (result.ec == std::errc() && result.ptr == end) {
            picture.hashes.push_back(hash);
        }
    }
    return picture;
}

std::vector<Bank> readBanks(const json::Value& item, const std::filesystem::path& folder) {
    std::vector<Bank> banks;
    for (const json::Value& written : item.listOf("files")) {
        const std::string name = written.textOf("file");
        if (!isInFolder(name)) {
            continue;
        }

        Bank bank;
        bank.file = folder / std::u8string(name.begin(), name.end());
        for (const json::Value& texture : written.listOf("textures")) {
            Picture picture = readPicture(texture);
            if (picture.index >= 0 && !picture.hashes.empty()) {
                bank.pictures.push_back(std::move(picture));
            }
        }
        if (!bank.pictures.empty()) {
            banks.push_back(std::move(bank));
        }
    }
    return banks;
}

Item readItem(const json::Value& written, Kind kind, const std::filesystem::path& folder) {
    Item item;
    item.kind = kind;
    item.rider = riderNumber(written.textOf("rider"));
    item.number = written.numberOf("outfit", 0);
    if (kind == Kind::kBoard) {
        item.number = written.numberOf("board", item.number);
    }
    item.name = mod_texts::toGameLetters(written.textOf("name"));
    item.banks = readBanks(written, folder);
    return item;
}

std::vector<Item> readItems(const json::Value& written, std::optional<Kind> kindOfFolder,
                            const std::filesystem::path& folder) {
    std::vector<Item> items;
    const auto add = [&](const json::Value& item, std::optional<Kind> kind) {
        if (!kind) {
            warn(mod_texts::utf8(folder.filename()) +
                 ": what is neither skin, board nor ui, but \"" + item.textOf("type") +
                 "\", is left out");
        } else if (Item read = readItem(item, *kind, folder); !read.banks.empty()) {
            items.push_back(std::move(read));
        }
    };

    if (const json::Value* list = written.find("items");
        list != nullptr && list->kind == json::Value::Kind::kList) {
        for (const json::Value& item : list->items) {
            add(item, kindNamed(item.textOf("type")));
        }
    } else {
        // The tool's first packages: one outfit or board, with all of it at the outside.
        const std::optional<Kind> kind = kindNamed(written.textOf("type"));
        add(written, kind ? kind : kindOfFolder);
    }
    return items;
}

std::optional<Package> readPackage(const std::filesystem::path& folder,
                                   std::optional<Kind> kindOfFolder) {
    std::ifstream file(folder / "texture.json", std::ios::binary);
    if (!file) {
        return std::nullopt; // Something else, such as mods/ui/title.
    }

    Package package;
    package.folder = mod_texts::utf8(folder.filename());
    const std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    const std::optional<json::Value> written = json::parse(text);
    if (!written) {
        warn(package.folder + ": its texture.json is damaged: left out");
        return std::nullopt;
    }

    const auto textOf = [&written](std::string_view name) {
        return mod_texts::toGameLetters(written->textOf(name));
    };
    package.title = textOf("title");
    if (package.title.empty()) {
        package.title = mod_texts::toGameLetters(package.folder);
    }
    package.author = textOf("author");
    package.description = textOf("description");
    package.version = textOf("version");
    package.items = readItems(*written, kindOfFolder, folder);
    if (package.items.empty()) {
        warn(package.folder + ": its texture.json names no pictures: left out");
        return std::nullopt;
    }
    return package;
}

void findIn(const std::filesystem::path& mods, ModCategory category, std::optional<Kind> kind,
            std::vector<Package>& packages) {
    const std::filesystem::path folder = mods / modFolderName(category);
    std::vector<std::filesystem::path> found;
    std::error_code error;
    std::filesystem::directory_iterator entries(folder, error);
    for (; !error && entries != std::filesystem::directory_iterator(); entries.increment(error)) {
        std::error_code ignored;
        if (entries->is_directory(ignored)) {
            found.push_back(entries->path());
        }
    }

    std::ranges::sort(found);
    for (const std::filesystem::path& path : found) {
        if (std::optional<Package> package = readPackage(path, kind)) {
            package->category = category;
            packages.push_back(std::move(*package));
        }
    }
}

} // namespace

std::string_view riderName(int rider) {
    return kRiderNames.at(static_cast<std::size_t>(rider));
}

std::optional<int> riderNumber(std::string_view name) {
    const auto found = std::ranges::find_if(
        kRiderNames, [name](std::string_view known) { return mod_texts::isSame(name, known); });
    return found != kRiderNames.end() ? std::optional(static_cast<int>(found - kRiderNames.begin()))
                                      : std::nullopt;
}

bool isFor(const Item& item, const Place& place) {
    // Outfit 0 is the rider's head or helmet, which goes with every outfit.
    const bool isForAll = item.kind == Kind::kOutfit && item.number == 0;
    return item.kind == place.kind && item.rider == place.rider &&
           (item.number == place.number || isForAll);
}

bool isFor(const Package& package, const Place& place) {
    return std::ranges::any_of(package.items,
                               [&place](const Item& item) { return isFor(item, place); });
}

bool isMadeFor(const Package& package, const Place& place) {
    const bool isDrawn = std::ranges::any_of(package.items, [&place](const Item& item) {
        return isFor(item, place) && item.number == place.number;
    });
    const bool hasOthers = std::ranges::any_of(package.items, [&place](const Item& item) {
        return item.kind == place.kind && item.rider == place.rider && item.number != 0;
    });
    return isDrawn || (!hasOthers && isFor(package, place));
}

std::string nameFor(const Package& package, const Place& place) {
    const auto named = std::ranges::find_if(package.items, [&place](const Item& item) {
        return isFor(item, place) && item.number == place.number && !item.name.empty();
    });
    return named != package.items.end() ? named->name : package.title;
}

std::vector<Package> findPackages(const std::filesystem::path& mods) {
    std::vector<Package> packages;
    findIn(mods, ModCategory::kSkins, Kind::kOutfit, packages);
    findIn(mods, ModCategory::kBoards, Kind::kBoard, packages);
    findIn(mods, ModCategory::kPacks, std::nullopt, packages);
    findIn(mods, ModCategory::kUi, Kind::kMenus, packages);
    return packages;
}

} // namespace custom_texture_packages
