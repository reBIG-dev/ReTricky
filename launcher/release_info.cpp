#include "release_info.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <tuple>
#include <vector>

namespace retricky::launcher {

namespace {

bool isDigit(char letter) {
    return letter >= '0' && letter <= '9';
}

bool isSpace(char letter) {
    return std::isspace(static_cast<unsigned char>(letter)) != 0;
}

std::string lowerCase(std::string text) {
    for (char& letter : text) {
        letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    }
    return text;
}

bool endsWith(const std::string& text, const std::string& ending) {
    return text.size() >= ending.size() &&
           text.compare(text.size() - ending.size(), ending.size(), ending) == 0;
}

// Adds a letter to the text in UTF-8.
void addLetter(std::string& text, std::uint32_t letter) {
    if (letter < 0x80) {
        text += static_cast<char>(letter);
        return;
    }

    // The first byte says how many follow; each of those holds six bits.
    const int following = letter < 0x800 ? 1 : letter < 0x10000 ? 2 : 3;
    const std::uint32_t firstByte = following == 1 ? 0xC0 : following == 2 ? 0xE0 : 0xF0;
    text += static_cast<char>(firstByte | (letter >> (6 * following)));
    for (int i = following - 1; i >= 0; --i) {
        text += static_cast<char>(0x80 | ((letter >> (6 * i)) & 0x3F));
    }
}

// Reads the four digits of a \uXXXX, which start at `at`. 0 if they are not there.
std::uint32_t readCode(const std::string& json, std::size_t at) {
    if (at + 4 > json.size()) {
        return 0;
    }
    return static_cast<std::uint32_t>(std::strtoul(json.substr(at, 4).c_str(), nullptr, 16));
}

// Reads what follows a \ in a JSON string, from `position` on, and leaves
// `position` at its last character.
void addEscaped(std::string& text, const std::string& json, std::size_t& position) {
    switch (json[position]) {
    case 'n':
        text += '\n';
        break;
    case 'r':
        text += '\r';
        break;
    case 't':
        text += '\t';
        break;
    case 'b':
    case 'f':
        break; // Nothing to show.
    case 'u': {
        std::uint32_t letter = readCode(json, position + 1);
        position = std::min(position + 4, json.size() - 1);

        // Letters above 0xFFFF, such as emoji, are written as two codes.
        if (letter >= 0xD800 && letter < 0xDC00 && json.compare(position + 1, 2, "\\u") == 0) {
            const std::uint32_t second = readCode(json, position + 3);
            letter = 0x10000 + ((letter - 0xD800) << 10) + ((second - 0xDC00) & 0x3FF);
            position = std::min(position + 6, json.size() - 1);
        }

        if (letter != 0 && (letter < 0xD800 || letter >= 0xE000)) {
            addLetter(text, letter);
        }
        break;
    }
    default:
        text += json[position]; // Such as \" or \/.
        break;
    }
}

// Finds the next "key": value in the JSON, from `position` on, and moves
// `position` past it. Gives the text of a string or a number, and an empty text
// for anything else (such as null). This is enough for the few fields read
// here; it is not a general JSON reader.
std::optional<std::string> nextValue(const std::string& json, const std::string& key,
                                     std::size_t& position) {
    const std::string quotedKey = "\"" + key + "\"";
    std::size_t at = json.find(quotedKey, position);
    while (at != std::string::npos) {
        std::size_t next = at + quotedKey.size();
        while (next < json.size() && isSpace(json[next])) {
            ++next;
        }

        if (next < json.size() && json[next] == ':') {
            ++next;
            while (next < json.size() && isSpace(json[next])) {
                ++next;
            }

            std::string value;
            if (next < json.size() && json[next] == '"') {
                for (++next; next < json.size() && json[next] != '"'; ++next) {
                    if (json[next] == '\\' && next + 1 < json.size()) {
                        addEscaped(value, json, ++next);
                    } else {
                        value += json[next];
                    }
                }
            } else {
                for (; next < json.size() && isDigit(json[next]); ++next) {
                    value += json[next];
                }
            }

            position = next;
            return value;
        }

        at = json.find(quotedKey, at + 1); // The text was a value, not a key.
    }

    return std::nullopt;
}

// Finds the download for a system among the release's files.
std::optional<ReleaseDownload> findDownload(const std::string& json,
                                            const std::string& systemName) {
    // GitHub gives these fields of each file in this order.
    std::size_t position = json.find("\"assets\"");

    while (position != std::string::npos) {
        const auto name = nextValue(json, "name", position);
        const auto size = nextValue(json, "size", position);
        const auto digest = nextValue(json, "digest", position); // "sha256:..."
        const auto address = nextValue(json, "browser_download_url", position);

        if (!name || !size || !digest || !address) {
            break;
        }

        const std::string lowerName = lowerCase(*name);
        const bool forThisSystem =
            lowerName.find(systemName) != std::string::npos && endsWith(lowerName, ".zip");
        if (forThisSystem && digest->rfind("sha256:", 0) == 0) {
            return ReleaseDownload{*name, *address, lowerCase(digest->substr(7)),
                                   std::strtoull(size->c_str(), nullptr, 10)};
        }
    }

    return std::nullopt;
}

} // namespace

std::optional<core::Version> parseVersion(const std::string& tag) {
    std::size_t at = !tag.empty() && (tag[0] == 'v' || tag[0] == 'V') ? 1 : 0;
    std::vector<int> numbers;
    while (true) {
        std::string digits;

        while (at < tag.size() && isDigit(tag[at])) {
            digits += tag[at++];
        }

        if (digits.empty() || digits.size() > 6) {
            return std::nullopt;
        }

        numbers.push_back(std::atoi(digits.c_str()));
        if (at == tag.size()) {
            break;
        }

        if (tag[at++] != '.') {
            return std::nullopt;
        }
    }

    if (numbers.size() < 2 || numbers.size() > 3) {
        return std::nullopt;
    }

    return core::Version{numbers[0], numbers[1], numbers.size() == 3 ? numbers[2] : 0};
}

std::string versionText(const core::Version& version) {
    std::string text = std::to_string(version.major) + "." + std::to_string(version.minor);
    if (version.patch != 0) {
        text += "." + std::to_string(version.patch);
    }
    return text;
}

bool isNewer(const core::Version& a, const core::Version& b) {
    return std::tie(a.major, a.minor, a.patch) > std::tie(b.major, b.minor, b.patch);
}

std::optional<Release> readRelease(const std::string& json, const std::string& systemName) {
    // GitHub gives a release's own fields in this order, with those of its author and
    // its files in between. Without one of them that text is just empty.
    std::size_t position = 0;
    const std::string page = nextValue(json, "html_url", position).value_or("");
    position = 0;
    const std::optional<std::string> tag = nextValue(json, "tag_name", position);
    const std::optional<core::Version> version = tag ? parseVersion(*tag) : std::nullopt;
    if (!version) {
        return std::nullopt;
    }

    Release release;
    release.version = *version;
    release.page = page;
    release.download = findDownload(json, systemName);
    release.name = nextValue(json, "name", position).value_or("");
    release.published = nextValue(json, "published_at", position).value_or("");
    release.notes = nextValue(json, "body", position).value_or("");
    return release;
}

} // namespace retricky::launcher
