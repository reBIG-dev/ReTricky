// See always_boost.h, and docs/game/cheats.md for what was found in the game.

#include "always_boost.h"

#include "game_call.h"
#include "race_riders.h"

#include <atomic>
#include <bit>
#include <cstdint>

namespace always_boost {
namespace {

// In a rider's object: the boost bar, a float from 0 to 1.
constexpr std::uint32_t kBoostBar = 0x1C;
constexpr std::uint32_t kFullBar = std::bit_cast<std::uint32_t>(1.0f);

// Set before the game starts and by the settings menu, on the window's thread.
std::atomic<bool> switchedOn = false;

} // namespace

void setOn(bool on) {
    switchedOn = on;
}

// Fills the bar in memory. The game's own function for that would also start
// Tricky mode, with its music and the announcer.
void applyEachFrame() {
    if (!switchedOn) {
        return;
    }

    for (const race_riders::PlayersRider& rider : race_riders::ofPlayers()) {
        if (!race_riders::waitsAtTheStart(rider)) {
            GameCall::memory().write32(rider.object + kBoostBar, kFullBar);
        }
    }
}

} // namespace always_boost
