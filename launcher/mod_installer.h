// Downloads mods from TrickyHub into the mods folder, in the background, one after another.
//
// Each mod gets a folder of its own, named after its id: mods/boards/kaori-anette-board.
#pragma once

#include "community_content.h"

#include <atomic>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace retricky::launcher {

class ModInstaller {
  public:
    struct Progress {
        enum class State { kNotHere, kWaiting, kDownloading, kUnpacking, kInstalled, kFailed };
        State state = State::kNotHere;
        int percent = 0; // Of the download.
    };

    // What happened to a mod, for a notice.
    struct Message {
        std::string text;
        bool good = false;
    };

    // modsFolder: where the mods go.
    // workFolder: for unfinished downloads. It is emptied after each.
    ModInstaller(std::filesystem::path modsFolder, std::filesystem::path workFolder);
    // Stops a download that is not finished.
    ~ModInstaller();

    ModInstaller(const ModInstaller&) = delete;
    ModInstaller& operator=(const ModInstaller&) = delete;

    // Downloads the mod, once those before it are done. Mods without a folder
    // (CommunityMod::folder) are left alone.
    void install(const CommunityMod& mod);

    Progress progressOf(const CommunityMod& mod) const;

    // Where the mod is, once it is installed.
    std::filesystem::path folderOf(const CommunityMod& mod) const;

    // Whether any mod's progress changed since the last call.
    bool takeChanged() {
        return changed_.exchange(false);
    }

    std::optional<Message> takeMessage();

  private:
    struct Job {
        CommunityMod mod;
        Progress progress;
    };

    void work();
    // Returns "", or what went wrong.
    std::string installNow(const CommunityMod& mod);
    void show(const std::string& id, Progress progress);

    std::filesystem::path modsFolder_;
    std::filesystem::path workFolder_;
    std::thread worker_;
    std::atomic<bool> stopping_ = false;
    std::atomic<bool> changed_ = false;

    mutable std::mutex lock_; // For what follows.
    std::vector<Job> jobs_;   // All since the launcher started.
    bool working_ = false;
    std::optional<Message> message_;
};

// Unpacks a mod's zip in the folder `unpacked`, which is there and empty, and moves the mod in it
// to `target`. Returns "", or what went wrong. The installer does this after each download.
std::string unpackMod(const std::filesystem::path& archive, const std::filesystem::path& unpacked,
                      const std::filesystem::path& target, const std::atomic<bool>& stopping);

} // namespace retricky::launcher
