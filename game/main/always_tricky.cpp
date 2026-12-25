// See always_tricky.h, and docs/game/cheats.md for what was found in the game.

#include "always_tricky.h"

#include "game_call.h"
#include "race_riders.h"

#include "retricky/kernel/guest_registers.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstdint>
#include <vector>

namespace always_tricky {
namespace {

// In a rider's object: the letters of TRICKY. That is a count of the uber tricks
// landed in this race, which goes on past six.
constexpr std::uint32_t kLetters = 0x56A8;
constexpr std::uint32_t kAllLetters = 6;

constexpr float kFullBar = 1.0f;

// The game's method of a rider that adds to the boost bar (a float). If that
// fills it, it starts Tricky mode with its music and the announcer.
constexpr std::uint32_t kAddBoost = 0x000329E0;

// The method of the game's sound object that starts Tricky mode's music for a
// rider, unless it is playing, and where the address of that object is.
constexpr std::uint32_t kStartTrickyMusic = 0x00115520;
constexpr std::uint32_t kSound = 0x001F82F4;

// Set before the game starts and by the settings menu, on the window's thread.
std::atomic<bool> switchedOn = false;

// What the cheat did for a rider in this race.
struct Given {
    std::uint32_t letters = 0; // How many the rider had not earned.
    std::uint32_t lettersLastFrame = 0;
    bool musicIsDue = false;
};

// Only used by the game thread that holds the CPU.
std::array<Given, race_riders::kMost> givenTo{};

// Calls a method of an object in the game with one argument, and leaves the
// registers as they were.
void callMethod(std::uint32_t method, std::uint32_t object, std::uint32_t argument) {
    RetrickyRegisters before{};
    retricky_read_registers(&before);
    RetrickyRegisters registers = before;
    registers.ecx = object;
    retricky_write_registers(&registers);
    retricky_call_guest_function(method, &argument, 1);
    retricky_write_registers(&before);
}

// Lights the letters that are missing and starts Tricky mode. With all six the
// game itself keeps the boost bar full and Tricky mode on.
void lightLetters(std::uint32_t rider, std::uint32_t letters, Given& given) {
    given.letters += kAllLetters - letters;
    given.lettersLastFrame = kAllLetters;
    GameCall::memory().write32(rider + kLetters, kAllLetters);
    callMethod(kAddBoost, rider, std::bit_cast<std::uint32_t>(kFullBar));
}

// Starts Tricky mode's music again after an uber trick, as it plays only once.
// A frame later, because the game may stop it for the trick just landed.
void keepMusicGoing(std::uint32_t rider, std::uint32_t letters, Given& given) {
    const std::uint32_t sound = GameCall::memory().read32(kSound);
    if (given.musicIsDue && sound != 0) {
        callMethod(kStartTrickyMusic, sound, rider);
    }
    given.musicIsDue = letters > given.lettersLastFrame;
    given.lettersLastFrame = letters;
}

void applyTo(std::uint32_t rider, Given& given) {
    auto& memory = GameCall::memory();
    const std::uint32_t letters = memory.read32(rider + kLetters);
    if (letters < given.lettersLastFrame) {
        given = {}; // "Restart" takes them all.
    }
    if (!switchedOn) {
        if (given.letters != 0) {
            memory.write32(rider + kLetters, letters - std::min(letters, given.letters));
        }
        given = {};
    } else if (letters < kAllLetters) {
        lightLetters(rider, letters, given);
    } else {
        keepMusicGoing(rider, letters, given);
    }
}

} // namespace

void setOn(bool on) {
    switchedOn = on;
}

void applyEachFrame() {
    const std::vector<race_riders::PlayersRider> riders = race_riders::ofPlayers();
    if (riders.empty()) {
        givenTo = {};
    }
    for (const race_riders::PlayersRider& rider : riders) {
        if (race_riders::waitsAtTheStart(rider)) {
            givenTo[rider.place] = {};
        } else {
            applyTo(rider.object, givenTo[rider.place]);
        }
    }
}

} // namespace always_tricky
