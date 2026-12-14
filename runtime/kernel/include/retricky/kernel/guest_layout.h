// Where the runtime puts things in the Xbox address space.
//
// The game's own code and data sit where its XBE says (from 0x00010000 up).
// Everything below is chosen by ReTricky. The addresses follow the console
// where it matters: the kernel lives above 0x80000000, as on a real Xbox.
#pragma once

#include <cstdint>

namespace retricky::kernel {

// Kernel variables the game imports (such as KeTickCount) and the processor
// control block that the fs register points to.
inline constexpr std::uint32_t kKernelDataAddress = 0x80010000;
inline constexpr std::uint32_t kKernelDataSize = 0x10000;

// The processor control block (KPCR) is the first page of the kernel data area.
inline constexpr std::uint32_t kProcessorControlBlockAddress = kKernelDataAddress;
inline constexpr std::uint32_t kProcessorControlBlockSize = 0x1000;

// The game's main thread stack: 1 MiB ending just below the kernel.
inline constexpr std::uint32_t kMainStackSize = 0x100000;
inline constexpr std::uint32_t kMainStackTop = 0x7FFF0000;

// Kernel functions get made-up addresses from here up: 0xFE000000 + ordinal.
// They are never read as memory; an indirect call to one is routed to the
// runtime's version of that function. The translated code expects this range.
inline constexpr std::uint32_t kKernelFunctionBase = 0xFE000000;

} // namespace retricky::kernel
