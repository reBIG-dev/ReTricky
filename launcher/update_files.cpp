#include "update_files.h"

#include <algorithm>
#include <array>
#include <system_error>
#include <vector>

namespace retricky::launcher {

#ifdef _WIN32
const char* const kLauncherProgram = "retricky-launcher.exe";
#else
const char* const kLauncherProgram = "retricky-launcher";
#endif

namespace {

constexpr const char* kReplacedEnding = ".before-update";

std::filesystem::path replacedName(std::filesystem::path path) {
    path += kReplacedEnding;
    return path;
}

// ReTricky's own letters, the only thing in the mods folder that comes with it.
const std::filesystem::path& ownLetters() {
    static const std::filesystem::path kLetters = "mods/ui/letters/ReTricky";
    return kLetters;
}

// True if one of the two is the other, or a folder it is in.
bool onTheSameWay(const std::filesystem::path& one, const std::filesystem::path& other) {
    const auto [inOne, inOther] = std::mismatch(one.begin(), one.end(), other.begin(), other.end());
    return inOne == one.end() || inOther == other.end();
}

// True for paths inside the player's own folders. Those that lead to ReTricky's own
// letters are not the player's.
bool belongsToThePlayer(const std::filesystem::path& relative) {
    if (onTheSameWay(relative, ownLetters())) {
        return false;
    }

    static const std::array<std::filesystem::path, 4> kFolders = {"game-data", "user-data", "mods",
                                                                  "logs"};
    return !relative.empty() &&
           std::find(kFolders.begin(), kFolders.end(), *relative.begin()) != kFolders.end();
}

// The update's files, relative to its folder, with the launcher last.
std::vector<std::filesystem::path> filesOf(const std::filesystem::path& update) {
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(update)) {
        const std::filesystem::path relative = entry.path().lexically_relative(update);
        if (entry.is_regular_file() && !belongsToThePlayer(relative)) {
            files.push_back(relative);
        }
    }
    std::stable_partition(files.begin(), files.end(), [](const std::filesystem::path& file) {
        return file != kLauncherProgram;
    });
    return files;
}

// What has been done for one file of the update, so that it can be undone.
struct Replacement {
    std::filesystem::path target;
    bool oldSetAside = false; // The file that was there has its other name.
    bool newInPlace = false;
};

// Puts one file in place, keeping the one that was there. Notes each step as soon as
// it is done.
void replaceFile(const std::filesystem::path& source, Replacement& replacement) {
    const std::filesystem::path& target = replacement.target;
    std::filesystem::create_directories(target.parent_path());
    if (std::filesystem::exists(target)) {
        std::filesystem::rename(target, replacedName(target));
        replacement.oldSetAside = true;
    }
    std::filesystem::rename(source, target);
    replacement.newInPlace = true;
}

// Undoes the steps that replaceFile got done.
void putBack(const Replacement& replacement) {
    std::error_code ignored;
    if (replacement.oldSetAside) {
        std::filesystem::rename(replacedName(replacement.target), replacement.target, ignored);
    } else if (replacement.newInPlace) {
        std::filesystem::remove(replacement.target, ignored);
    }
}

} // namespace

std::string putUpdateInPlace(const std::filesystem::path& update,
                             const std::filesystem::path& folder) {
    std::vector<Replacement> replacements;
    try {
        const std::vector<std::filesystem::path> files = filesOf(update);
        if (files.empty() || files.back() != kLauncherProgram) {
            return "The update has no launcher in it.";
        }

        // What an earlier update left must not be mistaken for this one's.
        removeReplacedFiles(folder);
        for (const std::filesystem::path& file : files) {
            replacements.push_back({folder / file, false, false});
            replaceFile(update / file, replacements.back());
        }
    } catch (const std::exception& problem) {
        for (const Replacement& replacement : replacements) {
            putBack(replacement);
        }

        return problem.what();
    }

    return "";
}

bool wasJustUpdated(const std::filesystem::path& folder) {
    std::error_code ignored;
    return std::filesystem::exists(replacedName(folder / kLauncherProgram), ignored);
}

bool removeReplacedFiles(const std::filesystem::path& folder) {
    bool allGone = true;
    std::error_code error;
    std::filesystem::recursive_directory_iterator entry(folder, error);
    for (; !error && entry != std::filesystem::recursive_directory_iterator();
         entry.increment(error)) {
        if (belongsToThePlayer(entry->path().lexically_relative(folder))) {
            entry.disable_recursion_pending();
        } else if (entry->path().extension() == kReplacedEnding) {
            std::error_code problem;
            std::filesystem::remove(entry->path(), problem);
            allGone = allGone && !problem;
        }
    }

    return allGone;
}

} // namespace retricky::launcher
