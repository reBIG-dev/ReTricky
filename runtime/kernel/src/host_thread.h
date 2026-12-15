// Starts host threads for game threads.
//
// Each call from one translated function to another is a real call on the
// host, so game code needs a much deeper host stack than a typical program.
// The standard library cannot choose a thread's stack size, so this uses the
// operating system directly.
#pragma once

#include <functional>

namespace retricky::kernel {

// Host stack size for every game thread.
inline constexpr unsigned long kHostStackSize = 32ul * 1024 * 1024;

// Runs body on a new detached host thread. Returns false if the thread could not be created.
bool startHostThread(std::function<void()> body);

} // namespace retricky::kernel
