// State shared by the kernel function implementations.
//
// Everything here is only touched by a thread that holds the guest CPU (see
// guest_cpu.h), so it needs no locks of its own: on the Xbox it was likewise
// only touched by the one CPU.
#pragma once

#include "retricky/core/guest_memory.h"
#include "retricky/kernel/address_allocator.h"
#include "retricky/kernel/file_system.h"
#include "retricky/kernel/kernel_exports.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace retricky::kernel {

// NTSTATUS values the game checks for.
namespace status {
inline constexpr std::uint32_t kSuccess = 0x00000000;
inline constexpr std::uint32_t kTimeout = 0x00000102;
inline constexpr std::uint32_t kPending = 0x00000103;
inline constexpr std::uint32_t kInvalidHandle = 0xC0000008;
inline constexpr std::uint32_t kInvalidParameter = 0xC000000D;
inline constexpr std::uint32_t kNoMemory = 0xC0000017;
inline constexpr std::uint32_t kConflictingAddresses = 0xC0000018;
inline constexpr std::uint32_t kObjectTypeMismatch = 0xC0000024;
inline constexpr std::uint32_t kMemoryNotAllocated = 0xC00000A0;

// Files
inline constexpr std::uint32_t kBufferOverflow = 0x80000005; // Warning: data did not fit
inline constexpr std::uint32_t kNoMoreFiles = 0x80000006;
inline constexpr std::uint32_t kInvalidInfoClass = 0xC0000003;
inline constexpr std::uint32_t kInfoLengthMismatch = 0xC0000004;
inline constexpr std::uint32_t kNoSuchFile = 0xC000000F;
inline constexpr std::uint32_t kInvalidDeviceRequest = 0xC0000010;
inline constexpr std::uint32_t kEndOfFile = 0xC0000011;
inline constexpr std::uint32_t kAccessDenied = 0xC0000022;
inline constexpr std::uint32_t kBufferTooSmall = 0xC0000023;
inline constexpr std::uint32_t kObjectNameInvalid = 0xC0000033;
inline constexpr std::uint32_t kObjectNameNotFound = 0xC0000034;
inline constexpr std::uint32_t kObjectNameCollision = 0xC0000035;
inline constexpr std::uint32_t kObjectPathNotFound = 0xC000003A;
inline constexpr std::uint32_t kMediaWriteProtected = 0xC00000A2;
inline constexpr std::uint32_t kFileIsADirectory = 0xC00000BA;
inline constexpr std::uint32_t kDirectoryNotEmpty = 0xC0000101;
inline constexpr std::uint32_t kNotADirectory = 0xC0000103;
} // namespace status

// The kernel object types the game uses. Each object starts with a 16-byte
// "dispatcher header" in guest memory, whose first byte is one of these:
//   +0 type, +1..+3 flags and size, +4 signal state, +8 list of waiting threads
// The game builds some of these objects itself (for example in its own
// variables) and hands them to the kernel by address.
namespace object_type {
inline constexpr std::uint8_t kNotificationEvent = 0;    // Stays signalled until cleared.
inline constexpr std::uint8_t kSynchronizationEvent = 1; // Releases one waiter, then resets.
inline constexpr std::uint8_t kMutant = 2;
inline constexpr std::uint8_t kSemaphore = 5;
inline constexpr std::uint8_t kThread = 6; // Signalled when the thread ends.
inline constexpr std::uint8_t kNotificationTimer = 8;
inline constexpr std::uint8_t kSynchronizationTimer = 9;
} // namespace object_type

inline constexpr std::uint32_t kDispatcherHeaderSize = 16;
inline constexpr std::uint32_t kSignalStateOffset = 4;

// Where the game's memory allocations go.
inline constexpr std::uint32_t kVirtualMemoryStart = 0x00010000;
inline constexpr std::uint32_t kVirtualMemoryEnd = 0x7FFF0000;
// Contiguous ("physical") memory and the kernel's pool, at the addresses where
// the Xbox maps its 64 MiB of RAM. The first 1 MiB holds the kernel itself.
inline constexpr std::uint32_t kPhysicalMemoryStart = 0x80100000;
inline constexpr std::uint32_t kPhysicalMemoryEnd = 0x84000000;
inline constexpr std::uint32_t kPhysicalMemoryBase = 0x80000000;

// What the kernel needs to know about the game's thread-local storage (from the XBE).
struct ThreadLocalStorage {
    std::uint32_t templateStart = 0; // Initial contents to copy into each thread's block
    std::uint32_t templateEnd = 0;
    std::uint32_t zeroFillSize = 0; // Bytes after the copied part that start as zeros
};

// A file or folder the game has open. The game sees a small kernel object in
// guest memory; this is the host side of it.
struct OpenFile {
    std::string guestPath; // As the game named it, for messages and relative paths
    std::filesystem::path hostPath;
    bool isDirectory = false;
    bool readOnly = false;     // On the disc, or a file the host would not open for writing
    bool isDeviceRoot = false; // The device itself, opened to ask about free space
    std::string devicePath;
    std::fstream stream; // Files only
    std::uint64_t position = 0;
    bool deleteOnClose = false;

    // Folder listing (NtQueryDirectoryFile): the matching entries, taken when
    // the listing starts, and the next one to return.
    bool listingStarted = false;
    std::vector<std::filesystem::directory_entry> listing;
    std::size_t nextListingEntry = 0;
};

struct KernelContext {
    core::GuestMemory* memory = nullptr;
    ThreadLocalStorage threadLocalStorage;

    AddressAllocator virtualMemory{kVirtualMemoryStart, kVirtualMemoryEnd};
    AddressAllocator physicalMemory{kPhysicalMemoryStart, kPhysicalMemoryEnd};

    // Handles the game holds, mapped to the guest address of the object.
    // Handles are multiples of 4 starting at 4, like on the console.
    std::map<std::uint32_t, std::uint32_t> handles;
    std::uint32_t nextHandle = 4;

    FileSystem fileSystem;
    // Open files and symbolic links, by the guest address of their kernel object.
    std::map<std::uint32_t, std::unique_ptr<OpenFile>> openFiles;
    std::map<std::uint32_t, std::string> openSymbolicLinks;
};

KernelContext& context();

// Shorthand for the guest memory.
inline core::GuestMemory& memory() {
    return *context().memory;
}

} // namespace retricky::kernel
