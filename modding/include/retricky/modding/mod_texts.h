// The titles and descriptions of mods. In their files they are UTF-8. The game's letters
// are Latin-1: one byte for a character, and not every character there is.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace mod_texts {

// With a "?" for a character that the game's letters do not have.
std::string toGameLetters(std::string_view utf8);
std::string toUtf8(std::string_view gameLetters);

// A path, or a part of one, in UTF-8. "" if it is not whole Unicode, which Windows allows.
std::string utf8(const std::filesystem::path& path);

// To sort and to compare. Only A to Z have small letters here.
std::string inSmallLetters(std::string_view text);
bool isSame(std::string_view a, std::string_view b);

} // namespace mod_texts
