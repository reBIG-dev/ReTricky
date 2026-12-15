// Game threads.
#pragma once

#include <cstdint>
#include <functional>

namespace retricky::kernel {

// Layout of the kernel's thread object (ETHREAD) fields the game reads.
inline constexpr std::uint32_t kThreadObjectSize = 0x200;
inline constexpr std::uint32_t kThreadTlsDataOffset =
    0x28; // Pointer to the thread-local storage block
inline constexpr std::uint32_t kThreadUniqueIdOffset = 0x12C; // What GetCurrentThreadId returns

// Layout of the processor control block (KPCR) the fs register points to.
inline constexpr std::uint32_t kPcrSize = 0x300;
inline constexpr std::uint32_t kPcrExceptionListOffset = 0x00;
inline constexpr std::uint32_t kPcrStackBaseOffset =
    0x04; // Also where the game finds its TLS slots
inline constexpr std::uint32_t kPcrStackLimitOffset = 0x08;
inline constexpr std::uint32_t kPcrSelfOffset = 0x1C;
inline constexpr std::uint32_t kPcrPrcbOffset = 0x20;
inline constexpr std::uint32_t kPcrIrqlOffset = 0x24;
inline constexpr std::uint32_t kPcrCurrentThreadOffset = 0x28;

// Interrupt request levels. At kDispatchLevel and above the Xbox does not
// switch threads, so ReTricky does not either.
inline constexpr std::uint8_t kPassiveLevel = 0;
inline constexpr std::uint8_t kDispatchLevel = 2;

// The running game thread's thread object and processor control block.
std::uint32_t currentThreadObject();
std::uint32_t currentPcr();

// Starts a host thread that does work for the kernel (such as running timer
// routines) rather than game code. It gets its own game stack and processor
// control block so it can call game functions, but it does not count as a
// game thread. body runs without holding the guest CPU.
void startServiceThread(const char* name, std::function<void()> body);

// False while the running thread has raised its interrupt level to dispatch
// level or above, when the console would not have switched threads.
bool currentThreadMayBePreempted();

} // namespace retricky::kernel
