// Game functions ReTricky supplies itself instead of translating them.
//
// tools/lifter/lift.py lists them (REPLACED_FUNCTIONS) by their address in the
// game and the name used here. The translated code calls these wherever the
// game called the original, the same way it calls any translated function:
// the arguments and return address are on the game's stack, and the function
// returns its result in eax and removes what the original removed.
//
// Controllers
//   The Xbox libraries the game was built with include a USB driver that talks
//   to the Xbox's own USB chip. A PC has no such chip, so ReTricky replaces the
//   driver's entry points and will feed controller input from the host instead
//   (SDL3, once the game has a window). Until then no controller is plugged in:
//   the game's own device lists stay empty, so it sees no pads.

#include "game_call.h"

#include "retricky/core/log.h"

#include <cstdint>
#include <string>

extern "C" {

// XInitDevices(number of device types, list of device types): the game says
// which kinds of devices it uses, and the original then starts the USB host
// controller and the drivers for pads, memory units and headsets. Nothing to
// start on a PC; the game's device lists stay empty until ReTricky fills them.
void replaced_XInitDevices(void) {
    GameCall call;
    retricky::core::logInfo("controllers", "The game asked for " +
                                               std::to_string(call.argument(0)) +
                                               " kinds of device");
    call.finish(2);
}

} // extern "C"
