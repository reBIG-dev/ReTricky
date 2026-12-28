// The game's functions that ReTricky runs something before or after.
//
// tools/lifter/lift.py lists them (WRAPPED_FUNCTIONS) and makes the translated code
// call this in their place, with the function's address and the game's own version of
// it. The registers and the stack are as the game left them for its own.
#pragma once

#include "retricky/kernel/lifted_code_hooks.h"

#include <cstdint>

extern "C" void retricky_run_wrapped_function(std::uint32_t address,
                                              RetrickyGuestFunction original);
