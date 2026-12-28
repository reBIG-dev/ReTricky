#include "system_programs.h"

#include <SDL3/SDL.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include <chrono>
#include <thread>

namespace retricky::launcher {

std::string systemProgram(const std::string& name) {
#ifdef _WIN32
    char folder[MAX_PATH] = {};
    const UINT length = GetSystemDirectoryA(folder, MAX_PATH);
    return std::string(folder, length) + "\\" + name + ".exe";
#else
    return name;
#endif
}

SDL_Process* startProgram(const std::vector<std::string>& arguments, SDL_ProcessIO output) {
    std::vector<const char*> pointers;
    for (const std::string& argument : arguments) {
        pointers.push_back(argument.c_str());
    }
    pointers.push_back(nullptr);

    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, pointers.data());
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, output);
#ifdef _WIN32
    // No console window opens. Elsewhere none would, and SDL could not say whether a
    // program in the background worked.
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
#endif
    SDL_Process* process = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    return process;
}

bool runToEnd(const std::vector<std::string>& arguments, const std::atomic<bool>& stopping,
              const std::function<void()>& meanwhile) {
    constexpr std::chrono::milliseconds kLookAgain{20};
    SDL_Process* process = startProgram(arguments, SDL_PROCESS_STDIO_NULL);
    if (process == nullptr) {
        return false;
    }

    int exitCode = -1;
    while (!SDL_WaitProcess(process, false, &exitCode)) {
        if (stopping) {
            SDL_KillProcess(process, true);
            SDL_WaitProcess(process, true, nullptr);
            exitCode = -1;
            break;
        }
        if (meanwhile) {
            meanwhile();
        }
        std::this_thread::sleep_for(kLookAgain);
    }
    SDL_DestroyProcess(process);
    return exitCode == 0;
}

} // namespace retricky::launcher
