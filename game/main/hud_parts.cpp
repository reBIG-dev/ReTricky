// See hud_parts.h, and docs/game/race-hud.md for what was found in the game.

#include "hud_parts.h"

#include "game_call.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace hud_parts {
namespace {

// The address of the game's main object, and in it that of the race (0 outside races).
constexpr std::uint32_t kGame = 0x001E3C7C;
constexpr std::uint32_t kGameRace = 0x72C;

// In the race: the address of what manages everything drawn over it. In that: the
// address of the race HUD.
constexpr std::uint32_t kRaceOverlays = 0x38;
constexpr std::uint32_t kRaceHud = 0x10;

// Where the game keeps the address of the function that draws the countdown, that
// function, and one that does nothing. The countdown itself goes on: the game draws it
// in the same frame as it starts it, so stopping it afterwards is one frame too late.
constexpr std::uint32_t kCountdownDrawing = 0x0019C588 + 0x30;
constexpr std::uint32_t kDrawCountdown = 0x000CB230;
constexpr std::uint32_t kDrawNothing = 0x000B5C10;

// In the race HUD: its lists of parts, one bit for each. The game uses one of the three
// at a time.
constexpr std::array<std::uint32_t, 3> kLists = {0x100, 0x104, 0x108};

constexpr std::uint32_t kAllParts = 0xFFFFFFFF;
constexpr std::uint32_t kScoreParts = 0x00000008    // The score.
                                      | 0x00010000  // The box with a trick's points.
                                      | 0x04000000  // The points of a combo,
                                      | 0x08000000; // and of big air.
constexpr std::uint32_t kTimerParts = 0x00000001    // The time of the race.
                                      | 0x00400000  // The difference at a checkpoint.
                                      | 0x00800000  // The last ten seconds.
                                      | 0x20000000; // The time that is left.

// Set before the game starts and by the settings menu, on the window's thread.
std::atomic<Shown> chosen;

// What has been taken off the lists of the race HUD at this address, to put it back
// when it is switched on again. Only used on the game's thread.
struct TakenOff {
    std::uint32_t raceHud = 0;
    std::array<std::uint32_t, kLists.size()> parts = {};
};
TakenOff takenOff;

std::uint32_t partsToLeaveOut(const Shown& shown) {
    if (!shown.any) {
        return kAllParts;
    }
    return (shown.score ? 0 : kScoreParts) | (shown.timer ? 0 : kTimerParts);
}

void takeOffLists(std::uint32_t raceHud, std::uint32_t leftOut) {
    if (takenOff.raceHud != raceHud) {
        takenOff = {raceHud, {}};
    }

    auto& memory = GameCall::memory();
    for (std::size_t i = 0; i < kLists.size(); ++i) {
        const std::uint32_t list = memory.read32(raceHud + kLists[i]);
        std::uint32_t& parts = takenOff.parts[i];
        if ((list & parts) != 0) {
            parts = 0; // The game has made the list anew, for another race.
        }

        const std::uint32_t whole = list | parts;
        parts = whole & leftOut;
        if (list != (whole & ~leftOut)) {
            memory.write32(raceHud + kLists[i], whole & ~leftOut);
        }
    }
}

} // namespace

void setShown(const Shown& shown) {
    chosen = shown;
}

void applyEachFrame() {
    auto& memory = GameCall::memory();
    const std::uint32_t game = memory.read32(kGame);
    const std::uint32_t race = game != 0 ? memory.read32(game + kGameRace) : 0;
    const std::uint32_t overlays = race != 0 ? memory.read32(race + kRaceOverlays) : 0;
    if (overlays == 0) {
        takenOff = {};
        return;
    }

    const Shown shown = chosen;
    if (const std::uint32_t raceHud = memory.read32(overlays + kRaceHud); raceHud != 0) {
        takeOffLists(raceHud, partsToLeaveOut(shown));
    }

    const std::uint32_t drawing = shown.any && shown.countdown ? kDrawCountdown : kDrawNothing;
    if (memory.read32(kCountdownDrawing) != drawing) {
        memory.write32(kCountdownDrawing, drawing);
    }
}

} // namespace hud_parts
