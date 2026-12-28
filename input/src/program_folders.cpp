#include "retricky/input/program_folders.h"

#include <SDL3/SDL.h>

#include <string>

namespace retricky::input {

namespace {

std::filesystem::path pathFromUtf8(const char* text) {
    const std::string bytes = text != nullptr ? text : "";
    return std::u8string(bytes.begin(), bytes.end());
}

} // namespace

std::filesystem::path programFolder() {
    return pathFromUtf8(SDL_GetBasePath());
}

std::filesystem::path playerFolder() {
#ifdef __APPLE__
    // A developer's build is not in an app, and keeps everything beside it.
    if (const std::filesystem::path app = appAround(programFolder()); !app.empty()) {
        if (startedByRecompLauncher()) {
            return app.parent_path() / "";
        }
        char* folder = SDL_GetPrefPath(nullptr, "ReTricky"); // It makes the folder too.
        const std::filesystem::path path = pathFromUtf8(folder);
        SDL_free(folder);
        if (!path.empty()) {
            return path;
        }
    }
#endif
    return programFolder();
}

bool startedByRecompLauncher() {
    const char* value = SDL_getenv("RECOMPLAUNCHER");
    return value != nullptr && std::string(value) == "1";
}

std::filesystem::path programFile(const char* name) {
    std::filesystem::path file = name;
#ifdef _WIN32
    file += ".exe";
#endif
    const std::filesystem::path app = appAround(programFolder());
    return (app.empty() ? programFolder() : app / "Contents" / "MacOS") / file;
}

std::filesystem::path appAround(const std::filesystem::path& folder) {
    // SDL ends its folders with a slash, which counts as an empty name.
    const std::filesystem::path resources = folder.has_filename() ? folder : folder.parent_path();
    const std::filesystem::path contents = resources.parent_path();
    const std::filesystem::path app = contents.parent_path();
    const bool isApp = resources.filename() == "Resources" && contents.filename() == "Contents" &&
                       app.extension() == ".app";
    return isApp ? app : std::filesystem::path();
}

} // namespace retricky::input
