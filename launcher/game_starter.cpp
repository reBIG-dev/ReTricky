#include "game_starter.h"

#include <utility>
#include <vector>

namespace retricky::launcher {

namespace {

#ifdef _WIN32
constexpr const char* kGameProgram = "retricky.exe";
#else
constexpr const char* kGameProgram = "retricky";
#endif

} // namespace

GameStarter::GameStarter(std::filesystem::path folder) : folder_(std::move(folder)) {}

GameStarter::~GameStarter() {
    // The game keeps running if the launcher closes first.
    if (process_) {
        SDL_DestroyProcess(process_);
    }
}

std::string GameStarter::start() {
    if (running()) {
        return "The game is already running.";
    }
    const std::filesystem::path program = folder_ / kGameProgram;
    if (!std::filesystem::exists(program)) {
        return std::string("Could not find ") + kGameProgram + " next to the launcher.";
    }
    if (!std::filesystem::exists(folder_ / "game-data" / "default.xbe")) {
        return "The game-data folder from your disc is missing next to the launcher.";
    }

    // The game reads its settings from user-data/game.toml, which the
    // settings screen has already written.
    const std::string programText = program.string();
    const std::string gameData = (folder_ / "game-data").string();
    const std::string userData = (folder_ / "user-data").string();
    const std::string folderText = folder_.string();
    std::vector<const char*> arguments = {programText.c_str(), "--game-data",    gameData.c_str(),
                                          "--user-data",       userData.c_str(), nullptr};

    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, arguments.data());
    SDL_SetStringProperty(properties, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING,
                          folderText.c_str());
    // In the background: no console window opens beside the game. Its
    // messages go to logs/retricky.log as always.
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    process_ = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    if (!process_) {
        return std::string("Could not start the game: ") + SDL_GetError();
    }
    return "";
}

bool GameStarter::running() {
    if (!process_) {
        return false;
    }
    int exitCode = 0;
    if (!SDL_WaitProcess(process_, false, &exitCode)) {
        return true;
    }
    SDL_DestroyProcess(process_);
    process_ = nullptr;
    return false;
}

} // namespace retricky::launcher
