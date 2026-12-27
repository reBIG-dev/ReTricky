#include "retricky/core/settings_file.h"

#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <iterator>

namespace retricky::core {

namespace {

std::string_view trimmed(std::string_view text) {
    const auto isSpace = [](char c) { return c == ' ' || c == '\t' || c == '\r'; };
    while (!text.empty() && isSpace(text.front())) {
        text.remove_prefix(1);
    }
    while (!text.empty() && isSpace(text.back())) {
        text.remove_suffix(1);
    }
    return text;
}

// Names are letters, digits, underscores and dashes.
bool isName(std::string_view text) {
    if (text.empty()) {
        return false;
    }
    for (char c : text) {
        const bool allowed = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                             (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!allowed) {
            return false;
        }
    }
    return true;
}

std::string problemAt(int line, std::string_view what) {
    return "line " + std::to_string(line) + ": " + std::string(what);
}

} // namespace

SettingsFile SettingsFile::fromText(std::string_view text) {
    SettingsFile file;
    std::string section;
    int lineNumber = 0;
    while (!text.empty()) {
        ++lineNumber;
        const std::size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);

        line = trimmed(line);
        if (line.empty() || line.front() == '#') {
            continue;
        }

        if (line.front() == '[') {
            const std::size_t close = line.find(']');
            const std::string_view rest =
                close == std::string_view::npos ? "" : trimmed(line.substr(close + 1));
            const std::string_view name =
                close == std::string_view::npos ? "" : trimmed(line.substr(1, close - 1));
            if (!isName(name) || (!rest.empty() && rest.front() != '#')) {
                file.problems_.push_back(problemAt(lineNumber, "not a section name"));
                section = "?";
            } else {
                section = name;
            }

            continue;
        }

        const std::size_t equals = line.find('=');
        if (equals == std::string_view::npos) {
            file.problems_.push_back(problemAt(lineNumber, "expected name = value"));
            continue;
        }
        const std::string_view key = trimmed(line.substr(0, equals));
        std::string_view valueText = trimmed(line.substr(equals + 1));
        if (!isName(key)) {
            file.problems_.push_back(problemAt(lineNumber, "not a setting name"));
            continue;
        }

        Value value;
        value.line = lineNumber;
        if (!valueText.empty() && valueText.front() == '"') {
            const std::size_t close = valueText.find('"', 1);
            const std::string_view after =
                close == std::string_view::npos ? "" : trimmed(valueText.substr(close + 1));
            if (close == std::string_view::npos || (!after.empty() && after.front() != '#')) {
                file.problems_.push_back(problemAt(lineNumber, "text not closed with \""));
                continue;
            }

            value.text = valueText.substr(1, close - 1);
            value.quoted = true;
        } else {
            // A comment may follow a true, false or number.
            const std::size_t hash = valueText.find('#');

            if (hash != std::string_view::npos) {
                valueText = trimmed(valueText.substr(0, hash));
            }

            if (valueText.empty()) {
                file.problems_.push_back(problemAt(lineNumber, "no value"));
                continue;
            }

            value.text = valueText;
        }

        const std::string name =
            section.empty() ? std::string(key) : section + "." + std::string(key);
        if (file.values_.count(name) != 0) {
            file.problems_.push_back(
                problemAt(lineNumber, name + " is set twice; the last is used"));
        } else {
            file.order_.push_back(name);
        }
        file.values_[name] = value;
    }
    return file;
}

std::optional<SettingsFile> SettingsFile::read(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return std::nullopt;
    }
    const std::string text{std::istreambuf_iterator<char>(stream),
                           std::istreambuf_iterator<char>()};
    return fromText(text);
}

std::optional<std::string> SettingsFile::text(std::string_view name) const {
    const auto found = values_.find(name);
    if (found == values_.end()) {
        return std::nullopt;
    }
    return found->second.text;
}

std::optional<bool> SettingsFile::yesOrNo(std::string_view name) const {
    const auto found = values_.find(name);
    if (found == values_.end()) {
        return std::nullopt;
    }
    const Value& value = found->second;
    if (!value.quoted && value.text == "true") {
        return true;
    }
    if (!value.quoted && value.text == "false") {
        return false;
    }
    problems_.push_back(problemAt(value.line, std::string(name) + " should be true or false"));
    return std::nullopt;
}

std::optional<double> SettingsFile::number(std::string_view name) const {
    const auto found = values_.find(name);
    if (found == values_.end()) {
        return std::nullopt;
    }
    const Value& value = found->second;
    if (!value.quoted) {
        errno = 0;
        char* end = nullptr;
        const double result = std::strtod(value.text.c_str(), &end);
        if (errno == 0 && end != value.text.c_str() && *end == '\0') {
            return result;
        }
    }
    problems_.push_back(problemAt(value.line, std::string(name) + " should be a number"));
    return std::nullopt;
}

std::vector<std::string> SettingsFile::names() const {
    return order_;
}

} // namespace retricky::core
