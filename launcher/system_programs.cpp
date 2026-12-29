#include "system_programs.h"

#include <SDL3/SDL.h>

#ifdef _WIN32
#include <windows.h>
#endif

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
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    SDL_Process* process = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    return process;
}

} // namespace retricky::launcher
