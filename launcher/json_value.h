// Reads single values out of JSON text, for the answers of GitHub and TrickyHub.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace retricky::launcher {

// Finds the next "key": value in the JSON, from `position` on, and moves
// `position` past it. Gives the text of a string or a number, and an empty text
// for anything else (such as null). This is enough for the few fields the launcher
// reads; it is not a general JSON reader.
std::optional<std::string> nextValue(const std::string& json, const std::string& key,
                                     std::size_t& position);

// The objects in the list "key": [{...}, {...}], each as its own piece of JSON.
std::vector<std::string> objectsIn(const std::string& json, const std::string& key);

// The texts in the list "key": ["...", "..."].
std::vector<std::string> textsIn(const std::string& json, const std::string& key);

// Adds a letter, given by its Unicode number, to the text in UTF-8.
void addLetter(std::string& text, std::uint32_t letter);

} // namespace retricky::launcher
