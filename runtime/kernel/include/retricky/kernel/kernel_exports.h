// The Xbox kernel functions and variables SSX Tricky imports.
//
// An XBE imports kernel exports by number ("ordinal"), not by name. This table
// gives each ordinal the game uses its name, how it is called and, once
// written, the runtime's version of it. The names and argument counts are
// public facts about the Xbox kernel's interface.
#pragma once

#include "retricky/core/guest_memory.h"

#include <cstdint>
#include <span>
#include <string_view>

namespace retricky::kernel {

enum class ExportKind {
    Function,
    Variable, // The game reads (and sometimes writes) it directly in memory.
};

// How arguments are passed and who removes them from the stack.
enum class CallingConvention {
    Stdcall,  // Arguments on the stack; the called function removes them. Most kernel functions.
    Fastcall, // First two arguments in ecx and edx, the rest on the stack, removed by the function.
    Cdecl,    // Arguments on the stack; the caller removes them. Used by DbgPrint.
};

class KernelCall;

// The runtime's version of a kernel function. Returns the result the game sees
// in eax (and edx, for the few functions that return 64-bit values).
using KernelFunction = std::uint64_t (*)(KernelCall& call);

struct KernelExport {
    std::uint32_t ordinal = 0;
    std::string_view name;
    ExportKind kind = ExportKind::Function;

    // For functions:
    CallingConvention convention = CallingConvention::Stdcall;
    std::uint32_t argumentCount = 0;
    KernelFunction implementation = nullptr; // nullptr: not written yet.

    // For variables:
    std::uint32_t variableSize = 0;
    std::uint32_t variableInitialValue = 0; // Stored in the first 4 bytes; the rest start as zeros.
};

// Every export SSX Tricky imports, ordered by ordinal.
std::span<const KernelExport> kernelExports();

// The export with this ordinal, or nullptr if ReTricky does not know it.
const KernelExport* findKernelExport(std::uint32_t ordinal);

// The arguments of one call to a kernel function, read from the game's
// registers and stack at the moment of the call.
class KernelCall {
  public:
    KernelCall(const KernelExport& function, core::GuestMemory& memory, std::uint32_t stackPointer,
               std::uint32_t ecx, std::uint32_t edx)
        : function_(function), memory_(memory), stackPointer_(stackPointer), ecx_(ecx), edx_(edx) {}

    const KernelExport& function() const {
        return function_;
    }
    core::GuestMemory& memory() const {
        return memory_;
    }

    // Argument number index, counting from 0, as a 32-bit value.
    std::uint32_t argument(std::uint32_t index) const;

    // Where the game will continue after the call.
    std::uint32_t returnAddress() const {
        return memory_.read32(stackPointer_);
    }

    // How many bytes the call removes from the game's stack when it returns:
    // the return address, plus the stack arguments unless the caller removes them.
    std::uint32_t bytesToPop() const;

  private:
    const KernelExport& function_;
    core::GuestMemory& memory_;
    std::uint32_t stackPointer_;
    std::uint32_t ecx_;
    std::uint32_t edx_;
};

} // namespace retricky::kernel
