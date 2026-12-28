// Keeps ReTricky up to date from its releases on GitHub.
//
// When the launcher opens, it asks GitHub for the latest release. If that is
// newer than this build and has a download for this system (release_info.h),
// the launcher offers it. Nothing is downloaded until the player says so.
// Updating then downloads the zip, checks it against the SHA-256 GitHub lists
// for it, unpacks it and puts its files over ReTricky's own (update_files.h).
// The player's disc files, saves and settings are never touched.
//
// Talking to GitHub and unpacking use the curl and tar programs that come
// with Windows 10 and later, macOS and Linux (unzip on Linux), so no network
// library is built in.
//
// Started by RecompLauncher, ReTricky leaves updating to it: it brings every release
// itself and has to know which files are there.
//
// All of this is only in builds made with RETRICKY_SELF_UPDATE (published
// releases). Other builds use updater_none.cpp, which never finds an update.
#pragma once

#include "release_info.h"

#include <atomic>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace retricky::launcher {

class Updater {
  public:
    enum class State {
        kChecking,   // Asking GitHub.
        kUpToDate,   // GitHub answered: there is nothing newer.
        kUnknown,    // Not asked, no answer, or no release to compare with.
        kAvailable,  // A newer release can be installed.
        kInstalling, // Downloading and putting the files in place.
        kInstalled,  // Done: the launcher should restart.
        kFailed,     // Installing went wrong; message() says why.
    };

    // folder: ReTricky's own files, where the update goes. On a Mac, the app.
    // playerFolder: the player's files, for the download and the log.
    Updater(std::filesystem::path folder, std::filesystem::path playerFolder);
    // Stops a download that is not finished. ReTricky is then as it was.
    ~Updater();

    Updater(const Updater&) = delete;
    Updater& operator=(const Updater&) = delete;

    // Clears away what the last update replaced, then starts asking GitHub.
    void startChecking();

    // Downloads and installs the newer release (when state() is kAvailable, or
    // kFailed to try again).
    void startInstalling();

    // Opens the launcher again after an update (when state() is kInstalled).
    // The caller then closes this one.
    void openLauncherAgain();

    State state() const {
        return state_;
    }

    // Whether ReTricky's files are being replaced, or have been and the launcher
    // must restart. Nothing else may use them now.
    bool replacingFiles() const {
        return state_ == State::kInstalling || state_ == State::kInstalled;
    }

    // Whether this is the first start after an update.
    bool justUpdated() const {
        return justUpdated_;
    }

    // How much of the update is downloaded, from 0 to 100.
    int percent() const {
        return percent_;
    }

    // The newer version, such as "1.1".
    std::string newVersion() const;

    // The latest release, with its notes: as GitHub says, or as it said the last time
    // if it has not answered (yet). Nothing if that is older than this build.
    std::optional<Release> latestRelease() const;

    // What went wrong, when installing failed.
    std::string message() const;

  private:
    void check();
    // Keeps a release for latestRelease, unless it is older than this build.
    void setLatestRelease(const std::optional<Release>& release);
    void install();
    // Runs a program and waits for it, unless the launcher closes first.
    // Returns what it printed, or nothing if it did not run to its end.
    std::optional<std::string> runProgram(const std::vector<std::string>& arguments);
    // Downloads the update to a file. Returns whether all of it came.
    bool download(const ReleaseDownload& update, const std::filesystem::path& target);
    void fail(const std::string& why);

    std::filesystem::path folder_;
    std::filesystem::path playerFolder_;
    std::thread worker_;
    std::atomic<State> state_ = State::kChecking;
    std::atomic<bool> stopping_ = false;
    std::atomic<int> percent_ = 0;
    bool justUpdated_ = false;
    mutable std::mutex lock_; // For the three below.
    std::optional<Release> latestRelease_;
    Release newRelease_; // When there is one, with its download.
    std::string message_;
};

} // namespace retricky::launcher
