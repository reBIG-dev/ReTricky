// Kernel objects: handles, and waiting for objects to be signalled.
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <span>

namespace retricky::kernel {

// ---- Handles ----

std::uint32_t createHandle(std::uint32_t objectAddress);
// The object a handle refers to, or 0 if the handle is not open.
std::uint32_t objectForHandle(std::uint32_t handle);
bool closeHandle(std::uint32_t handle);

// ---- Objects in kernel memory ----

// Allocates zeroed kernel memory for an object the kernel creates itself (for
// example an event made with NtCreateEvent). Fatal if memory runs out.
std::uint32_t allocateKernelObject(std::uint32_t size);

// Sets an object's signal state and wakes any threads waiting for a change.
void setSignalState(std::uint32_t objectAddress, std::int32_t state);
std::int32_t signalState(std::uint32_t objectAddress);

// Wakes threads blocked in waitForObjects() so they look at their objects again.
// Called after anything a waiter may be waiting for has changed.
void notifyWaiters();

// ---- Waiting ----

using Deadline = std::optional<std::chrono::steady_clock::time_point>;

// Turns a kernel timeout into a deadline. timeoutAddress points to a 64-bit
// count of 100-nanosecond units: negative means "this long from now", positive
// means "at this system time". 0 (no pointer) means wait forever.
Deadline deadlineFromTimeout(std::uint32_t timeoutAddress);

inline constexpr std::uint32_t kWaitAll = 0;
inline constexpr std::uint32_t kWaitAny = 1;

// Waits until the objects are signalled (all of them, or any one), or the
// deadline passes. Gives the guest CPU up while waiting. Returns the status
// the game expects: STATUS_WAIT_0 + index of the object that ended the wait
// (0 for wait-all), or STATUS_TIMEOUT.
std::uint32_t waitForObjects(std::span<const std::uint32_t> objects, std::uint32_t waitType,
                             const Deadline& deadline);

// Gives the guest CPU up until condition() is true or the deadline passes.
// condition() is checked while holding the CPU. Returns false on timeout.
template <typename Condition> bool waitUntil(Condition condition, const Deadline& deadline);

// Used by waitUntil.
std::uint64_t waitGeneration();
bool waitForChange(std::uint64_t generation, const Deadline& deadline);

template <typename Condition> bool waitUntil(Condition condition, const Deadline& deadline) {
    while (!condition()) {
        if (!waitForChange(waitGeneration(), deadline)) {
            return condition();
        }
    }
    return true;
}

} // namespace retricky::kernel
