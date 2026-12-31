// See mod_texts.h.

#include "retricky/modding/mod_texts.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <system_error>

namespace mod_texts {
namespace {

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

// Whether the bytes are whole characters. Linux allows any bytes in the name of a file.
bool isUtf8(std::string_view text) {
    for (std::size_t i = 0; i < text.size();) {
        const std::size_t start = i;
        const auto first = static_cast<std::uint8_t>(text[start]);
        const std::uint32_t character = readUtf8(text, i);

        // The lowest character for each number of bytes: a lower one is written with fewer.
        const std::size_t bytes = first < 0x80 ? 1 : first < 0xE0 ? 2 : first < 0xF0 ? 3 : 4;
        const std::uint32_t lowest = bytes == 1   ? 0
                                     : bytes == 2 ? 0x80
                                     : bytes == 3 ? 0x800
                                                  : 0x10000;
        const bool isHalf = character >= 0xD800 && character <= 0xDFFF;
        if (i - start != bytes || (first >= 0x80 && first < 0xC0) || first >= 0xF8 ||
            character < lowest || character > 0x10FFFF || isHalf) {
            return false;
        }
    }
    return true;
}

char toSmall(char character) {
    return character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a')
                                                : character;
}

} // namespace

std::string toGameLetters(std::string_view utf8) {
    std::string text;
    for (std::size_t i = 0; i < utf8.size();) {
        const std::uint32_t character = readUtf8(utf8, i);
        if (character < 0x20) {
            text += ' '; // Such as a new line.
        } else if (character < 0x7F || (character >= 0xA0 && character <= 0xFF)) {
            text += static_cast<char>(character);
        } else {
            text += '?';
        }
    }
    return text;
}

std::string toUtf8(std::string_view gameLetters) {
    std::string converted;
    for (const char character : gameLetters) {
        const auto code = static_cast<unsigned char>(character);
        if (code < 0x80) {
            converted += character;
        } else {
            converted += static_cast<char>(0xC0 | code >> 6);
            converted += static_cast<char>(0x80 | (code & 0x3F));
        }
    }
    return converted;
}

std::string utf8(const std::filesystem::path& path) {
    try {
        const std::u8string text = path.u8string();
        const std::string name(text.begin(), text.end());
        return isUtf8(name) ? name : "";
    } catch (const std::system_error&) {
        return "";
    }
}

std::string inSmallLetters(std::string_view text) {
    std::string small(text);
    std::ranges::transform(small, small.begin(), toSmall);
    return small;
}

bool isSame(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, {}, toSmall, toSmall);
}

} // namespace mod_texts
