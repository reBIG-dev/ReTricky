// Where the runtime puts things in the Xbox address space.
//
// The game's own code and data sit where its XBE says (from 0x00010000 up).
// Everything below is chosen by ReTricky; see also kernel_context.h for where
// the game's memory allocations go. The addresses follow the console
// where it matters: the kernel lives above 0x80000000, as on a real Xbox.
#pragma once

#include <cstdint>

namespace retricky::kernel {

// Kernel variables the game imports, such as KeTickCount.
inline constexpr std::uint32_t kKernelDataAddress = 0x80010000;
inline constexpr std::uint32_t kKernelDataSize = 0x10000;

// Kernel functions get made-up addresses from here up: 0xFE000000 + ordinal.
// They are never read as memory; an indirect call to one is routed to the
// runtime's version of that function. The translated code expects this range.
inline constexpr std::uint32_t kKernelFunctionBase = 0xFE000000;

} // namespace retricky::kernel
