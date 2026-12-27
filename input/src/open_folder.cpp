#include "retricky/input/open_folder.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <string_view>
#include <system_error>

namespace retricky::input {

std::string fileAddress(const std::filesystem::path& folder) {
    const std::u8string path = folder.generic_u8string(); // With / on every system.
    std::string address = "file://";
    if (path.rfind(u8"//", 0) == 0) {
        address = "file:"; // A folder on another computer: its name comes next.
    } else if (path.rfind(u8"/", 0) != 0) {
        address += "/"; // Before a drive's letter.
    }

    constexpr std::string_view kNotAllowed = " %#?\"<>[]^`{|}";
    for (const char8_t byte : path) {
        const char character = static_cast<char>(byte);
        if (kNotAllowed.find(character) != std::string_view::npos) {
            char code[4];
            std::snprintf(code, sizeof(code), "%%%02X", static_cast<unsigned>(byte));
            address += code;
        } else {
            address += character;
        }
    }

    return address;
}

std::string openFolder(const std::filesystem::path& folder) {
    std::error_code problem;
    const std::filesystem::path whole = std::filesystem::absolute(folder, problem);
    if (!problem) {
        std::filesystem::create_directories(whole, problem);
    }
    if (problem) {
        return "Could not make the folder: " + problem.message();
    }
    if (!SDL_OpenURL(fileAddress(whole).c_str())) {
        return std::string("Could not open the folder: ") + SDL_GetError();
    }
    return "";
}

} // namespace retricky::input
