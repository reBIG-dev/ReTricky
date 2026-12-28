// Starts the game (retricky.exe, which comes with the launcher) and notices when it ends.
#pragma once

#include <SDL3/SDL.h>

#include <filesystem>
#include <string>

namespace retricky::launcher {

class GameStarter {
  public:
    // folder: the player's files, with game-data and user-data.
    explicit GameStarter(std::filesystem::path folder);
    ~GameStarter();

    GameStarter(const GameStarter&) = delete;
    GameStarter& operator=(const GameStarter&) = delete;

    // Starts the game. Returns "" if it started, otherwise why it could not.
    std::string start();

    // True while the game runs.
    bool running();

  private:
    std::filesystem::path folder_;
    SDL_Process* process_ = nullptr;
};

} // namespace retricky::launcher
