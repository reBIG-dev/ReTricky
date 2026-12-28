// See custom_map_packages.h.

#include "retricky/modding/custom_map_packages.h"

#include "retricky/modding/json.h"
#include "retricky/modding/mod_texts.h"

#include "retricky/core/log.h"

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <system_error>

namespace custom_map_packages {
namespace {

using mod_texts::inSmallLetters;
using mod_texts::utf8;
using Bytes = std::vector<std::uint8_t>;

template <typename Contents> Contents readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// ---- The archive ----

constexpr std::string_view kNameInPackage = "data/models/custom";
constexpr std::string_view kModelsFolder = "data/models/";
// The size of the list, the number of files and, for each file, where it starts and
// its size.
constexpr std::size_t kListStart = 6;
constexpr std::size_t kPlaceAndSize = 6;
constexpr std::size_t kAlignment = 128;
// Places and sizes are 3 bytes.
constexpr std::size_t kLargestArchive = std::size_t{1} << 24;
// The names of the texture files with an ending such as _L.xsh have only this many
// letters of the course's name, as in megapl_L.xsh.
constexpr std::size_t kLettersBeforeEnding = 6;

struct PackedFile {
    std::string name;
    std::span<const std::uint8_t> contents;
};

std::uint32_t readNumber(std::span<const std::uint8_t> bytes, std::size_t position, int size) {
    std::uint32_t number = 0;
    for (int i = 0; i < size; ++i) {
        number = number << 8 | bytes[position + static_cast<std::size_t>(i)];
    }
    return number;
}

void addNumber(Bytes& bytes, std::size_t number, int size) {
    for (int shift = 8 * (size - 1); shift >= 0; shift -= 8) {
        bytes.push_back(static_cast<std::uint8_t>(number >> shift));
    }
}

std::size_t aligned(std::size_t position) {
    return (position + kAlignment - 1) / kAlignment * kAlignment;
}

// The files in a map's archive, or none if it is not one.
std::vector<PackedFile> listFiles(std::span<const std::uint8_t> archive) {
    if (archive.size() < kListStart || readNumber(archive, 0, 2) != 0xC0FB) {
        return {};
    }

    std::vector<PackedFile> files;
    const std::uint32_t count = readNumber(archive, 4, 2);
    std::size_t position = kListStart;
    for (std::uint32_t i = 0; i < count; ++i) {
        if (archive.size() - position < kPlaceAndSize) {
            return {};
        }
        const std::size_t start = readNumber(archive, position, 3);
        const std::size_t size = readNumber(archive, position + 3, 3);
        position += kPlaceAndSize;

        const auto nameStart = archive.begin() + static_cast<std::ptrdiff_t>(position);
        const auto nameEnd = std::find(nameStart, archive.end(), std::uint8_t{0});
        std::string name(nameStart, nameEnd);
        if (nameEnd == archive.end() || start > archive.size() || size > archive.size() - start ||
            !name.starts_with(kNameInPackage)) {
            return {};
        }

        position += name.size() + 1;
        files.push_back({std::move(name), archive.subspan(start, size)});
    }
    return files;
}

std::string nameFor(std::string_view course, std::string_view nameInPackage) {
    const std::string_view ending = nameInPackage.substr(kNameInPackage.size());
    const bool isShortened = ending.starts_with("_L.") || ending.starts_with("_B.");
    std::string name(kModelsFolder);
    name += isShortened ? course.substr(0, kLettersBeforeEnding) : course;
    name += ending;
    return name;
}

// ---- The folders ----

// The first part of the file is enough to see that it is a map's archive.
bool isMapsArchive(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::string start(kListStart + kPlaceAndSize + kNameInPackage.size(), '\0');
    file.read(start.data(), static_cast<std::streamsize>(start.size()));
    return file && start.starts_with("\xC0\xFB") && start.ends_with(kNameInPackage);
}

std::filesystem::path findPreview(const std::filesystem::path& folder, const std::string& json) {
    std::error_code error;
    for (const std::string& name :
         {readText(json, "titleImage"), readText(json, "preview"), std::string("preview.png")}) {
        // A map can only name a file of its own.
        const bool isInFolder = !name.empty() && name.find("..") == std::string::npos &&
                                name.find(':') == std::string::npos && name.front() != '/' &&
                                name.front() != '\\';
        if (isInFolder && std::filesystem::is_regular_file(folder / name, error)) {
            return folder / name;
        }
    }
    return {};
}

std::optional<Map> readMap(const std::filesystem::path& folder) {
    Map map;
    map.folder = utf8(folder.filename());
    map.course = folder / "custom.big";
    std::error_code error;
    if (!std::filesystem::is_regular_file(map.course, error)) {
        retricky::core::logWarning("custom-maps", map.folder + " has no custom.big: left out");
        return std::nullopt;
    }

    if (!isMapsArchive(map.course)) {
        retricky::core::logWarning("custom-maps", map.folder +
                                                      ": its custom.big was not made by the map "
                                                      "converter, or is damaged: left out");
        return std::nullopt;
    }

    const auto json = readFile<std::string>(folder / "Slopesmith.json");
    map.title = readText(json, "title");
    map.author = readText(json, "author");
    map.description = readText(json, "description");
    map.version = readText(json, "version");
    map.preview = findPreview(folder, json);

    if (map.title.empty()) {
        map.title = readText(json, "level");
    }
    if (map.title.empty()) {
        map.title = map.folder;
    }
    if (map.author.empty()) {
        map.author = "Unknown";
    }
    return map;
}

} // namespace

std::string readText(std::string_view text, std::string_view name) {
    const std::optional<json::Value> values = json::parse(text);
    return values ? mod_texts::toGameLetters(values->textOf(name)) : "";
}

std::optional<Bytes> renamedFor(std::string_view course, std::span<const std::uint8_t> archive) {
    std::vector<PackedFile> files = listFiles(archive);
    if (files.empty()) {
        return std::nullopt;
    }

    std::size_t listEnd = kListStart;
    for (PackedFile& file : files) {
        file.name = nameFor(course, file.name);
        listEnd += kPlaceAndSize + file.name.size() + 1;
    }

    Bytes renamed;
    renamed.reserve(archive.size() + kAlignment);
    addNumber(renamed, 0xC0FB, 2);
    addNumber(renamed, listEnd - 4, 2);
    addNumber(renamed, files.size(), 2);
    std::size_t place = aligned(listEnd);
    for (const PackedFile& file : files) {
        if (place >= kLargestArchive) {
            return std::nullopt;
        }
        addNumber(renamed, place, 3);
        addNumber(renamed, file.contents.size(), 3);
        renamed.insert(renamed.end(), file.name.begin(), file.name.end());
        renamed.push_back(0);
        place = aligned(place + file.contents.size());
    }

    for (const PackedFile& file : files) {
        renamed.resize(aligned(renamed.size()));
        renamed.insert(renamed.end(), file.contents.begin(), file.contents.end());
    }
    return renamed;
}

std::vector<Map> findMaps(const std::filesystem::path& mapsFolder) {
    std::vector<Map> maps;
    std::error_code error;
    std::filesystem::directory_iterator folders(mapsFolder, error);
    for (; !error && folders != std::filesystem::directory_iterator(); folders.increment(error)) {
        std::error_code ignored;
        if (!folders->is_directory(ignored) || utf8(folders->path().filename()).starts_with(".")) {
            continue;
        }
        if (std::optional<Map> map = readMap(folders->path())) {
            maps.push_back(std::move(*map));
        }
    }

    std::ranges::sort(maps, [](const Map& a, const Map& b) {
        return std::pair(inSmallLetters(a.title), a.folder) <
               std::pair(inSmallLetters(b.title), b.folder);
    });
    return maps;
}

} // namespace custom_map_packages
