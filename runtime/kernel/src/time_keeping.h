// The kernel's clocks.
#pragma once

#include <cstdint>

namespace retricky::kernel {

// The current date and time as the kernel reports it: 100-nanosecond units
// since 1 January 1601 (UTC).
std::uint64_t systemTime();

// 100-nanosecond units since the game started ("interrupt time" on the Xbox).
std::uint64_t interruptTime();

// Starts a host thread that keeps the game's KeTickCount variable (milliseconds
// since start) up to date.
void startTickThread(std::uint32_t tickCountAddress);

} // namespace retricky::kernel
