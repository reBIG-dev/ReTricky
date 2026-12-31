// Runs small programs that come with the system, such as curl, without a console window.
#pragma once

#include <SDL3/SDL_process.h>

#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace retricky::launcher {

// A program that comes with the system. On Windows that is the one in the
// system's own folder: another tar on the PC (such as Git's) may not open zips.
std::string systemProgram(const std::string& name);

// Starts a program without a console window. Null if it could not be started.
SDL_Process* startProgram(const std::vector<std::string>& arguments, SDL_ProcessIO output);

// Runs a program to its end, and stops it early once `stopping` is true. `meanwhile` is
// called again and again while it runs. Returns whether the program did its work.
bool runToEnd(const std::vector<std::string>& arguments, const std::atomic<bool>& stopping,
              const std::function<void()>& meanwhile = {});

} // namespace retricky::launcher
