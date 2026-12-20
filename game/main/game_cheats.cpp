// The game's own cheats, switched on with ReTricky's options.
//
// The game keeps each cheat as one byte. Entering a cheat's button code on the
// title screen flips its byte; the functions that decide whether a track,
// rider, outfit or board is unlocked answer "yes" while the "Unlock
// everything" byte is set (0x00068C00, 0x00068C30, 0x0006A290 and
// 0x0006A2F0). See docs/game/cheats.md.

#include "game_cheats.h"

#include "game_call.h"

#include <cstdint>

namespace game_cheats {
namespace {

// The game's "Unlock everything" byte (1 = on).
constexpr std::uint32_t kUnlockEverything = 0x001E13A8;

bool unlockEverything = false;

} // namespace

void setUnlockEverything(bool on) {
    unlockEverything = on;
}

void applyEachFrame() {
    if (unlockEverything) {
        auto& memory = GameCall::memory();
        memory.write8(kUnlockEverything, 1);
    }
}

} // namespace game_cheats
