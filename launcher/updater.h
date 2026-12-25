// Keeps the launcher up to date from ReTricky's releases on GitHub.
//
// When the launcher opens, it asks GitHub for the latest release. If that is
// newer than this build and has a download for this system (a .zip whose
// name holds "windows", "linux" or "macos"), the launcher offers it. Updating
// downloads the zip, checks it against the SHA-256 GitHub lists for it,
// unpacks it, and puts its files over the launcher's own. Files in use are
// renamed to *.old first (Windows lets a running program be renamed); they
// are cleared away the next time the launcher opens. game-data and user-data
// are never touched.
//
// Talking to GitHub and unpacking use the curl and tar programs that come
// with Windows 10 and later, macOS and Linux (unzip on Linux), so no network
// library is built in.
//
// All of this is only in builds made with RETRICKY_SELF_UPDATE (published
// releases). Other builds use updater_none.cpp, which never finds an update.
#pragma once

#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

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

    // folder: the launcher's own folder, where the update goes.
    explicit Updater(std::filesystem::path folder);
    ~Updater();

    Updater(const Updater&) = delete;
    Updater& operator=(const Updater&) = delete;

    // Removes *.old files left by the last update, then starts asking GitHub.
    void startChecking();

    // Downloads and installs the newer release (when state() is kAvailable).
    void startInstalling();

    // Opens the launcher again after an update (when state() is kInstalled).
    // The caller then closes this one.
    void openLauncherAgain();

    State state() const {
        return state_;
    }
    // The newer version, such as "0.2.0".
    std::string newVersion() const;
    // What went wrong, when installing failed.
    std::string message() const;

  private:
    void check();
    void install();
    void fail(const std::string& why);

    std::filesystem::path folder_;
    std::thread worker_;
    std::atomic<State> state_ = State::kChecking;
    mutable std::mutex lock_;
    std::string newVersion_;
    std::string downloadUrl_;
    std::string downloadName_;
    std::string downloadSha256_;
    std::string message_;
};

} // namespace retricky::launcher
