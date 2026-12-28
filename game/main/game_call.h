// One call from the game to a function ReTricky supplies itself (see
// replaced_functions.cpp and replaced_direct3d.cpp).
//
// The game passes arguments on its stack ("stdcall") or, for "fastcall"
// functions, the first two in ecx and edx. The replacement reads them through
// this class and ends with finish(), which puts the result in eax and removes
// the return address and the stack arguments, as the original function did.
#pragma once

#include "retricky/core/guest_memory.h"
#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/kernel.h"

#include <cstdint>

class GameCall {
  public:
    GameCall() {
        retricky_read_registers(&registers_);
    }

    // Stack argument number index, counting from 0.
    std::uint32_t argument(std::uint32_t index) const {
        return memory().read32(registers_.esp + 4 + 4 * index);
    }

    // Gives the game's own function another one. For wrapped functions.
    void setArgument(std::uint32_t index, std::uint32_t value) const {
        memory().write32(registers_.esp + 4 + 4 * index, value);
    }

    // Where the game carries on afterwards, which tells who called.
    std::uint32_t returnAddress() const {
        return memory().read32(registers_.esp);
    }

    // The first two arguments of a fastcall function.
    std::uint32_t ecx() const {
        return registers_.ecx;
    }
    std::uint32_t edx() const {
        return registers_.edx;
    }

    static retricky::core::GuestMemory& memory() {
        return *retricky::kernel::installedMemory();
    }

    // Returns to the game with result in eax, removing the return address and
    // stackArgumentCount arguments.
    void finish(std::uint32_t stackArgumentCount, std::uint32_t result = 0) {
        registers_.eax = result;
        registers_.esp += 4 + 4 * stackArgumentCount;
        retricky_write_registers(&registers_);
    }

  private:
    RetrickyRegisters registers_{};
};
