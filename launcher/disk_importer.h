// Imports the game from the player's own disc image: checks that it is the
// supported disc, then copies its files into game-data, in the background so
// the launcher keeps drawing.
//
// The files go into a "game-data.importing" folder first, which is renamed to
// game-data only once everything is copied, so a stopped import never leaves
// a game-data folder that looks complete.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

namespace retricky::launcher {

class DiskImporter {
  public:
    enum class State { kIdle, kWorking, kDone, kFailed };

    // folder: where game-data goes (the launcher's own folder).
    explicit DiskImporter(std::filesystem::path folder);
    ~DiskImporter();

    DiskImporter(const DiskImporter&) = delete;
    DiskImporter& operator=(const DiskImporter&) = delete;

    // True if game-data already holds the game.
    bool diskImported() const;

    // Starts importing a disc image. Does nothing if an import is running.
    void start(const std::filesystem::path& image);

    State state() const {
        return state_;
    }
    // How far the copy has got, from 0 to 100.
    int percent() const;
    // What is happening, or what went wrong, for the screen.
    std::string message() const;

  private:
    void run(std::filesystem::path image);
    void setMessage(const std::string& text);

    std::filesystem::path folder_;
    std::thread worker_;
    std::atomic<State> state_ = State::kIdle;
    std::atomic<std::uint64_t> bytesDone_ = 0;
    std::atomic<std::uint64_t> bytesTotal_ = 0;
    mutable std::mutex messageLock_;
    std::string message_;
};

} // namespace retricky::launcher
