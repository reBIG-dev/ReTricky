// See json.h.

#include "retricky/modding/json.h"

#include "retricky/modding/mod_texts.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <system_error>

namespace json {
namespace {

void addUtf8(std::string& text, std::uint32_t character) {
    const auto add = [&text](std::uint32_t byte) { text += static_cast<char>(byte); };
    if (character < 0x80) {
        add(character);
    } else if (character < 0x800) {
        add(0xC0 | character >> 6);
        add(0x80 | (character & 0x3F));
    } else if (character < 0x10000) {
        add(0xE0 | character >> 12);
        add(0x80 | (character >> 6 & 0x3F));
        add(0x80 | (character & 0x3F));
    } else {
        add(0xF0 | character >> 18);
        add(0x80 | (character >> 12 & 0x3F));
        add(0x80 | (character >> 6 & 0x3F));
        add(0x80 | (character & 0x3F));
    }
}

class Parser {
  public:
    explicit Parser(std::string_view text) : text_(text) {}

    std::optional<Value> parseAll() {
        constexpr std::string_view kByteOrderMark = "\xEF\xBB\xBF";
        accept(kByteOrderMark);
        Value value;
        if (!parseValue(value, 0)) {
            return std::nullopt;
        }
        skipSpaces();
        return position_ == text_.size() ? std::optional(std::move(value)) : std::nullopt;
    }

  private:
    // Mods come from anywhere: a file cannot make this call itself without end.
    static constexpr int kMostDepth = 32;

    void skipSpaces() {
        const std::size_t next = text_.find_first_not_of(" \t\r\n", position_);
        position_ = std::min(next, text_.size());
    }

    bool accept(std::string_view expected) {
        if (!text_.substr(position_).starts_with(expected)) {
            return false;
        }
        position_ += expected.size();
        return true;
    }

    bool parseValue(Value& value, int depth) {
        skipSpaces();
        if (depth > kMostDepth || position_ >= text_.size()) {
            return false;
        }

        switch (text_[position_]) {
        case '{':
            value.kind = Value::Kind::kObject;
            return parseItems(value, '}', depth);
        case '[':
            value.kind = Value::Kind::kList;
            return parseItems(value, ']', depth);
        case '"':
            value.kind = Value::Kind::kText;
            return parseText(value.text);
        default:
            return parseWord(value) || parseNumber(value);
        }
    }

    // The values of a list or an object, up to and including its end.
    bool parseItems(Value& value, char end, int depth) {
        ++position_;
        skipSpaces();
        if (accept({&end, 1})) {
            return true;
        }

        do {
            if (value.kind == Value::Kind::kObject && !parseName(value)) {
                return false;
            }
            if (!parseValue(value.items.emplace_back(), depth + 1)) {
                return false;
            }
            skipSpaces();
        } while (accept(","));
        return accept({&end, 1});
    }

    bool parseName(Value& object) {
        skipSpaces();
        if (!parseText(object.names.emplace_back())) {
            return false;
        }
        skipSpaces();
        return accept(":");
    }

    bool parseText(std::string& text) {
        if (!accept("\"")) {
            return false;
        }

        while (position_ < text_.size()) {
            const char character = text_[position_++];
            if (character == '"') {
                return true;
            }
            if (character != '\\') {
                text += character;
            } else if (!parseEscaped(text)) {
                return false;
            }
        }
        return false;
    }

    // What follows a backslash.
    bool parseEscaped(std::string& text) {
        if (position_ >= text_.size()) {
            return false;
        }

        constexpr std::string_view kWritten = "nrtbf";
        constexpr std::string_view kMeant = "\n\r\t\b\f";
        const char kind = text_[position_++];
        if (kind == 'u') {
            return parseCode(text);
        }
        const std::size_t known = kWritten.find(kind);
        text += known != std::string_view::npos ? kMeant[known] : kind;
        return true;
    }

    bool parseHex(std::uint32_t& number) {
        const std::string_view digits = text_.substr(position_, 4);
        const auto [end, error] =
            std::from_chars(digits.data(), digits.data() + digits.size(), number, 16);
        position_ += digits.size();
        return error == std::errc() && digits.size() == 4 && end == digits.data() + 4;
    }

    // Four digits, or twice that for the characters that need two of them.
    bool parseCode(std::string& text) {
        std::uint32_t character = 0;
        if (!parseHex(character)) {
            return false;
        }

        const bool isFirstHalf = character >= 0xD800 && character < 0xDC00;
        if (isFirstHalf && accept("\\u")) {
            std::uint32_t second = 0;
            if (!parseHex(second)) {
                return false;
            }
            character = 0x10000 + ((character & 0x3FF) << 10 | (second & 0x3FF));
        }
        addUtf8(text, character);
        return true;
    }

    bool parseWord(Value& value) {
        if (accept("null")) {
            return true;
        }
        const bool isTrue = accept("true");
        if (!isTrue && !accept("false")) {
            return false;
        }
        value.kind = Value::Kind::kBoolean;
        value.number = isTrue ? 1 : 0;
        return true;
    }

    bool parseNumber(Value& value) {
        value.kind = Value::Kind::kNumber;
        const std::size_t length =
            std::min(text_.find_first_not_of("+-.0123456789eE", position_), text_.size()) -
            position_;

        // Not std::from_chars: on a Mac it only reads whole numbers.
        const std::string number(text_.substr(position_, length));
        char* end = nullptr;
        value.number = std::strtod(number.c_str(), &end);
        position_ += static_cast<std::size_t>(end - number.c_str());
        return end != number.c_str() && number[0] != '+' && std::isfinite(value.number);
    }

    std::string_view text_;
    std::size_t position_ = 0;
};

} // namespace

const Value* Value::find(std::string_view name) const {
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (mod_texts::isSame(names[i], name)) {
            return &items[i];
        }
    }
    return nullptr;
}

std::string Value::textOf(std::string_view name) const {
    const Value* value = find(name);
    return value != nullptr ? value->text : "";
}

int Value::numberOf(std::string_view name, int otherwise) const {
    const Value* value = find(name);
    if (value == nullptr) {
        return otherwise;
    }

    if (value->kind == Kind::kText) {
        const char* end = value->text.data() + value->text.size();
        int whole = 0;
        const auto result = std::from_chars(value->text.data(), end, whole);
        return result.ec == std::errc() ? whole : otherwise;
    }
    const bool isInRange = std::abs(value->number) <= std::numeric_limits<int>::max();
    return value->kind == Kind::kNumber && isInRange ? static_cast<int>(value->number) : otherwise;
}

const std::vector<Value>& Value::listOf(std::string_view name) const {
    static const std::vector<Value> none;
    const Value* value = find(name);
    return value != nullptr && value->kind == Kind::kList ? value->items : none;
}

std::optional<Value> parse(std::string_view text) {
    return Parser(text).parseAll();
}

std::string inQuotes(std::string_view text) {
    std::string written = "\"";
    for (const char character : text) {
        if (character == '"' || character == '\\') {
            written += '\\';
        }
        written += static_cast<unsigned char>(character) < 0x20 ? '?' : character;
    }
    return written + "\"";
}

} // namespace json
