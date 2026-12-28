// Builds the game's code from the player's own disc, once its files are
// imported (see disk_importer.h).
//
// Releases of ReTricky hold nothing from the disc, so retricky.exe needs a
// library with the game's code (game-code.dll) that can only be made on the
// player's PC. A release comes with everything for that in its "installer"
// folder: a script (tools/lifter/build_game_code.py), Python to run it and a
// C compiler. This runs the script in the background and follows how far it is.
//
// Developer builds have no "installer" folder: their retricky.exe holds the
// game's code already, and there is nothing to build.
#pragma once

#include <SDL3/SDL.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace retricky::launcher {

class GameBuilder {
  public:
    enum class State { kIdle, kWorking, kDone, kFailed };

    // folder: the player's files, with game-data; the library goes there too.
    // programFolder: ReTricky's own files, with the "installer" folder.
    GameBuilder(std::filesystem::path folder, const std::filesystem::path& programFolder);
    // Stops the building if it is not finished. The next time it goes on from
    // the last step that was.
    ~GameBuilder();

    GameBuilder(const GameBuilder&) = delete;
    GameBuilder& operator=(const GameBuilder&) = delete;

    // True if the game's code is missing, or is from another version of
    // ReTricky than this one.
    bool needed() const {
        return needed_;
    }

    // Starts building. Does nothing if that is going on already.
    void start();

    State state() const {
        return state_;
    }
    // How far the building has got, from 0 to 100.
    int percent() const {
        return percent_;
    }
    // What is happening, or what went wrong, for the screen.
    std::string message() const;

  private:
    // Looks at the files to see whether the code is there and current.
    bool codeIsCurrent() const;
    void run();
    // Starts the script. Null if it could not be started.
    SDL_Process* startScript() const;
    // Reads what the script prints until it ends.
    void follow(SDL_Process* script, std::ofstream& log);
    void readLine(const std::string& line);
    void setMessage(const std::string& text);

    std::filesystem::path folder_;
    std::filesystem::path installer_; // The "installer" folder that came with ReTricky.
    std::thread worker_;
    std::atomic<State> state_ = State::kIdle;
    std::atomic<bool> needed_ = false;
    std::atomic<bool> stopping_ = false;
    std::atomic<int> percent_ = 0;
    std::string problem_; // What the script said went wrong.
    mutable std::mutex messageLock_;
    std::string message_;
};

} // namespace retricky::launcher
