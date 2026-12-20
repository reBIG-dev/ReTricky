// A report of what each game thread is doing, written to the log every 10
// seconds.
//
// When the game seems stuck, the report shows which thread is waiting and in
// which kernel function, and which is running game code and where (the last
// loop it was seen in). The bookkeeping is a few atomic writes per kernel
// call, cheap enough to keep on in every build.
#pragma once

#include "retricky/kernel/kernel_exports.h"

#include <cstdint>
#include <string_view>

namespace retricky::kernel::thread_report {

// Starts the thread that writes the report.
void start();

// Called on a game thread when it starts and ends. id is the thread's number
// as shown in "Started thread" log lines.
void threadStarted(std::uint32_t id);
void threadEnded();

// Called around every kernel function the running thread calls.
void enteringKernelFunction(const KernelExport& function);
void leftKernelFunction();

// Called from loops in the game code (only while another thread is waiting
// for the CPU, see guest_cpu.h), with the loop's address in the game.
void inLoop(std::uint32_t address);

// The number of the game thread the calling host thread runs (0 if none),
// and the name of the kernel function it is in (empty while it runs game
// code).
std::uint32_t currentThreadNumber();
std::string_view currentKernelFunction();

} // namespace retricky::kernel::thread_report
