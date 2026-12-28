// See custom_map_packages.h.

#include "custom_map_packages.h"

#include "retricky/core/log.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <system_error>

namespace custom_map_packages {
namespace {

using Bytes = std::vector<std::uint8_t>;

std::string utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

template <typename Contents> Contents readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// ---- Slopesmith.json ----

bool isSpace(char character) {
    return character == ' ' || character == '\t' || character == '\r' || character == '\n';
}

std::size_t skipSpaces(std::string_view json, std::size_t position) {
    while (position < json.size() && isSpace(json[position])) {
        ++position;
    }
    return position;
}

// The end of the text whose opening quote is at start: the place of its closing quote.
std::size_t endOfText(std::string_view json, std::size_t start) {
    for (std::size_t i = start + 1; i < json.size(); ++i) {
        if (json[i] == '\\') {
            ++i;
        } else if (json[i] == '"') {
            return i;
        }
    }
    return std::string_view::npos;
}

// Where the value with this name starts, among the outermost names.
std::size_t findValue(std::string_view json, std::string_view name) {
    int depth = 0;
    for (std::size_t i = 0; i < json.size(); ++i) {
        if (json[i] == '{' || json[i] == '[') {
            ++depth;
        } else if (json[i] == '}' || json[i] == ']') {
            --depth;
        } else if (json[i] == '"') {
            const std::size_t end = endOfText(json, i);
            if (end == std::string_view::npos) {
                return end;
            }

            const std::size_t after = skipSpaces(json, end + 1);
            const bool isName = after < json.size() && json[after] == ':';
            if (depth == 1 && isName && json.substr(i + 1, end - i - 1) == name) {
                return skipSpaces(json, after + 1);
            }
            i = end;
        }
    }

    return std::string_view::npos;
}

void addCharacter(std::string& text, std::uint32_t character) {
    if (character < 0x20) {
        text += ' '; // Such as a new line.
    } else if (character < 0x7F || (character >= 0xA0 && character <= 0xFF)) {
        text += static_cast<char>(character);
    } else {
        text += '?';
    }
}

// Reads the character at position, of one or more bytes, and moves past it.
std::uint32_t readUtf8(std::string_view text, std::size_t& position) {
    const auto first = static_cast<std::uint8_t>(text[position++]);
    std::uint32_t character = first;
    if (first >= 0xF0) {
        character = first & 0x07;
    } else if (first >= 0xE0) {
        character = first & 0x0F;
    } else if (first >= 0xC0) {
        character = first & 0x1F;
    }

    while (first >= 0xC0 && position < text.size() &&
           (static_cast<std::uint8_t>(text[position]) & 0xC0) == 0x80) {
        character = character << 6 | (static_cast<std::uint8_t>(text[position++]) & 0x3F);
    }
    return character;
}

// Reads what follows a backslash, and moves past it.
std::uint32_t readEscaped(std::string_view text, std::size_t& position) {
    if (position >= text.size()) {
        return '?';
    }

    const char kind = text[position++];
    if (kind == 'u') {
        std::uint32_t character = 0;
        for (int i = 0; i < 4 && position < text.size() &&
                        std::isxdigit(static_cast<unsigned char>(text[position])) != 0;
             ++i) {
            const std::string digit(1, text[position++]);
            character = character << 4 | static_cast<std::uint32_t>(std::stoi(digit, nullptr, 16));
        }
        return character;
    }

    const bool isBlank = kind == 'n' || kind == 'r' || kind == 't' || kind == 'b' || kind == 'f';
    return isBlank ? ' ' : static_cast<std::uint8_t>(kind);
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

std::string inSmallLetters(std::string text) {
    std::ranges::transform(text, text.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    return text;
}

} // namespace

std::string readText(std::string_view json, std::string_view name) {
    const std::size_t start = findValue(json, name);
    if (start >= json.size() || json[start] != '"') {
        return "";
    }

    const std::size_t end = endOfText(json, start);
    if (end == std::string_view::npos) {
        return "";
    }

    const std::string_view written = json.substr(start + 1, end - start - 1);
    std::string text;
    for (std::size_t i = 0; i < written.size();) {
        if (written[i] == '\\') {
            ++i;
            addCharacter(text, readEscaped(written, i));
        } else {
            addCharacter(text, readUtf8(written, i));
        }
    }
    return text;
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
