// The runtime's stand-in for the Xbox kernel.
//
// Before the game starts, installKernel() fills in the XBE's kernel import
// table: each function entry gets a made-up address that the translated code
// routes back here, and each variable entry gets the address of a copy of that
// variable in guest memory. When the game later calls a kernel function, the
// call arrives in callKernelFunction(), which runs the runtime's version of it
// or, if there is none yet, stops the game with a message naming the function.
#pragma once

#include "retricky/core/guest_memory.h"
#include "retricky/xbe/xbe_file.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>

namespace retricky::kernel {

class KernelSetupError : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

// A function of the translated code, or a stand-in for one: it takes and
// returns everything through the guest CPU registers and stack.
using GuestFunction = void (*)();

// Prepares the kernel for this XBE, which must already be loaded into memory
// (see xbe_loader.h).
// Throws KernelSetupError if the game imports something ReTricky does not know.
void installKernel(core::GuestMemory& memory, const xbe::XbeFile& xbe);

// Gives the game its drives (see file_system.h): the disc is the folder
// rtinstall extracted it to, and the hard disk (saves and cache) is a folder of
// the user's. Call after installKernel().
void mountFolders(const std::filesystem::path& gameData, const std::filesystem::path& userData);

// Lets the game read a file of the host's where it asks for one of its own, and ends
// that again (see FileSystem::replaceFile). Call from the game's threads.
void replaceFile(std::string_view guestPath, const std::filesystem::path& file);
void removeFileReplacement(std::string_view guestPath);

// Where a file of the game's is on the host, such as "\\??\\U:\\name" for one beside its
// saves. Nothing if the path is on no device yet.
std::optional<std::filesystem::path> hostPath(std::string_view guestPath);

// The stand-in for the kernel function at this made-up address, or nullptr if
// the address is not one of them.
GuestFunction lookupKernelFunction(std::uint32_t address);

// The guest address of an imported kernel variable, or 0 if the game does not import it.
std::uint32_t kernelVariableAddress(std::uint32_t ordinal);

// The guest memory given to installKernel(), or nullptr before then.
core::GuestMemory* installedMemory();

// Allocates zeroed, page-aligned memory the way MmAllocateContiguousMemory
// does for the game, for runtime code that builds objects the game will use.
// Returns the guest address, or 0 if there is no room.
std::uint32_t allocateContiguousMemory(std::uint32_t size);

// Lets the game's other threads run while this game thread waits for
// something outside the game, such as the window showing a frame. The Xbox
// did the same: a thread waiting for the screen let the others (loading,
// sound) carry on. Only one game thread runs at a time (see guest_cpu.h), so
// without this the whole game would stop during the wait.
class OtherGameThreadsMayRun {
  public:
    OtherGameThreadsMayRun();
    ~OtherGameThreadsMayRun();
    OtherGameThreadsMayRun(const OtherGameThreadsMayRun&) = delete;
    OtherGameThreadsMayRun& operator=(const OtherGameThreadsMayRun&) = delete;
};

// How long the calling game thread has been without the CPU since it
// started: in all (waiting for something, or for its turn), and waiting for
// its turn alone. For finding where a slow frame's time went.
struct CpuWaits {
    std::chrono::steady_clock::duration withoutCpu{};
    std::chrono::steady_clock::duration waitingForTurn{};
};
CpuWaits cpuWaitsOfThisThread();

// The longest time another game thread than the calling one kept the CPU
// while some thread waited for it, since the last call, for the log (for
// example "thread 4, 25 ms in NtReadFile"). Empty if none did.
std::string takeLongestCpuHold();

// Runs one call from the game to kernel function number ordinal.
void callKernelFunction(std::uint32_t ordinal);

// Starts the game at its entry point on a new game thread, and returns once
// every game thread has finished. Call installKernel() first.
void runGame(std::uint32_t entryPoint);

} // namespace retricky::kernel
