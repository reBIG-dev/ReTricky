// Text without the spaces around it, for the launcher's small text files.
#pragma once

#include <string_view>

namespace retricky::launcher {

inline std::string_view trimmed(std::string_view text) {
    constexpr std::string_view kSpaces = " \t\r";
    const std::size_t first = text.find_first_not_of(kSpaces);
    if (first == std::string_view::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(kSpaces);
    return text.substr(first, last - first + 1);
}

} // namespace retricky::launcher
