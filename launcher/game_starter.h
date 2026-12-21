// Starts the game (retricky.exe beside the launcher) and notices when it ends.
#pragma once

#include <SDL3/SDL.h>

#include <filesystem>
#include <string>

namespace retricky::launcher {

class GameStarter {
  public:
    // folder: where the game, game-data and user-data are.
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
