#include "json_value.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace retricky::launcher {

namespace {

bool isDigit(char letter) {
    return letter >= '0' && letter <= '9';
}

bool isSpace(char letter) {
    return std::isspace(static_cast<unsigned char>(letter)) != 0;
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

// Reads the text whose opening " is at `position`, and leaves `position` at its closing one.
std::string readText(const std::string& json, std::size_t& position) {
    std::string text;
    for (++position; position < json.size() && json[position] != '"'; ++position) {
        if (json[position] == '\\' && position + 1 < json.size()) {
            addEscaped(text, json, ++position);
        } else {
            text += json[position];
        }
    }
    return text;
}

// Where the list "key": [ starts: just after its [. npos if there is none.
std::size_t startOfList(const std::string& json, const std::string& key) {
    const std::string quotedKey = "\"" + key + "\"";
    std::size_t at = json.find(quotedKey);
    while (at != std::string::npos) {
        std::size_t next = at + quotedKey.size();
        while (next < json.size() && (isSpace(json[next]) || json[next] == ':')) {
            ++next;
        }
        if (next < json.size() && json[next] == '[') {
            return next + 1;
        }
        at = json.find(quotedKey, at + 1);
    }
    return std::string::npos;
}

} // namespace

std::vector<std::string> objectsIn(const std::string& json, const std::string& key) {
    std::vector<std::string> objects;
    std::size_t start = 0; // Of the object being read.
    int depth = 0;         // How many { and [ are open.
    for (std::size_t i = startOfList(json, key); i < json.size(); ++i) {
        const char letter = json[i];
        if (letter == '"') {
            readText(json, i); // What is in a text does not count.
        } else if (letter == '{' || letter == '[') {
            if (depth == 0) {
                start = i;
            }
            ++depth;
        } else if (letter == '}' || letter == ']') {
            if (depth == 0) {
                break; // The end of the list.
            }
            --depth;
            if (depth == 0) {
                objects.push_back(json.substr(start, i - start + 1));
            }
        }
    }
    return objects;
}

std::vector<std::string> textsIn(const std::string& json, const std::string& key) {
    std::vector<std::string> texts;
    for (std::size_t i = startOfList(json, key); i < json.size() && json[i] != ']'; ++i) {
        if (json[i] == '"') {
            texts.push_back(readText(json, i));
        }
    }
    return texts;
}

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
                value = readText(json, next);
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

} // namespace retricky::launcher
