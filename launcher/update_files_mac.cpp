// Updating on a Mac (see update_files.h): ReTricky is one app, which is replaced whole.
// `folder` is the app itself, such as /Applications/ReTricky.app.
#include "update_files.h"

#include <system_error>

namespace retricky::launcher {

const char* const kLauncherProgram = "ReTricky.app";

namespace {

std::filesystem::path replacedName(std::filesystem::path app) {
    app += ".before-update";
    return app;
}

} // namespace

std::string putUpdateInPlace(const std::filesystem::path& update,
                             const std::filesystem::path& folder) {
    const std::filesystem::path newApp = update / kLauncherProgram;
    std::error_code problem;
    if (!std::filesystem::exists(newApp / "Contents" / "Info.plist", problem)) {
        return "The update has no app in it.";
    }

    // What an earlier update left must not be mistaken for this one's.
    removeReplacedFiles(folder);

    // The running launcher keeps working from the app under its other name.
    std::filesystem::rename(folder, replacedName(folder), problem);
    if (problem) {
        return "Could not move " + folder.string() + ": " + problem.message();
    }

    std::filesystem::rename(newApp, folder, problem);
    if (problem) {
        const std::string why = "Could not put the new app in place: " + problem.message();
        std::filesystem::rename(replacedName(folder), folder, problem);
        return why;
    }

    return "";
}

bool wasJustUpdated(const std::filesystem::path& folder) {
    std::error_code ignored;
    return std::filesystem::exists(replacedName(folder), ignored);
}

bool removeReplacedFiles(const std::filesystem::path& folder) {
    std::error_code problem;
    std::filesystem::remove_all(replacedName(folder), problem);
    return !problem;
}

} // namespace retricky::launcher
