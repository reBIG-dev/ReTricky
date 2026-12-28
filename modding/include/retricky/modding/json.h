// Reads the JSON files of mods, such as texture.json.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace json {

struct Value {
    enum class Kind { kNothing, kBoolean, kNumber, kText, kList, kObject };

    Kind kind = Kind::kNothing;     // Also for null.
    double number = 0;              // 1 for true.
    std::string text;               // In UTF-8.
    std::vector<Value> items;       // Of a list, or the values of an object.
    std::vector<std::string> names; // Of an object's values, one for each of the items.

    // The value with this name, in small or capital letters. Null if there is none, or this
    // is no object.
    const Value* find(std::string_view name) const;

    // The same for a text, or empty; and for a whole number, which can also be written as a
    // text.
    std::string textOf(std::string_view name) const;
    int numberOf(std::string_view name, int otherwise) const;
    // The same for a list, or an empty one.
    const std::vector<Value>& listOf(std::string_view name) const;
};

// Nothing if the text is not JSON.
std::optional<Value> parse(std::string_view text);

// A text as it is written in a JSON file, with its quotes.
std::string inQuotes(std::string_view text);

} // namespace json
