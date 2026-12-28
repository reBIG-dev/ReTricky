// The game's own cheats and its fog, changed with ReTricky's options.
//
// The game keeps each cheat as one byte. Entering a cheat's button code on the
// title screen flips its byte; the functions that decide whether a track,
// rider, outfit or board is unlocked answer "yes" while the "Unlock
// everything" byte is set (0x00068C00, 0x00068C30, 0x0006A290 and
// 0x0006A2F0). See docs/game/cheats.md.

#include "game_cheats.h"

#include "game_call.h"

#include "retricky/core/log.h"
#include "retricky/kernel/guest_registers.h"

#include <atomic>
#include <bit>
#include <cstdint>
#include <string>

namespace game_cheats {
namespace {

// The game's "Unlock everything" byte (1 = on).
constexpr std::uint32_t kUnlockEverything = 0x001E13A8;

// How thick the game makes the fog of a course where it snows (a float, 30 in
// the game). The function that sets a course's fog (0x000FD3E0), the only one
// that reads it, multiplies by it and adds the fog of clear weather. So with 0
// a snowy course gets the same fog as a clear one.
constexpr std::uint32_t kSnowfallFog = 0x001C0A30;
constexpr float kGameSnowfallFog = 30.0f;

// In the game's race object: whether it snows (one byte), and the address of
// the race's rules, which hold the number of players.
constexpr std::uint32_t kRaceSnows = 0x78;
constexpr std::uint32_t kRaceRules = 0x1C;
constexpr std::uint32_t kRulesPlayers = 0x7C;

// In the race object: the address of the falling snow, which the game makes
// right after its roll. It is 0 until then.
constexpr std::uint32_t kRaceFallingSnow = 0x80;

// The function that sets a course's fog, and the lights that go with it, from
// the race object. Its object is the game's drawing object.
constexpr std::uint32_t kSetCourseFog = 0x000FD3E0;

// The address of the game's main object, which holds those of its drawing
// object and its race object (0 outside races).
constexpr std::uint32_t kGame = 0x001E3C7C;
constexpr std::uint32_t kGameDrawing = 0x720;
constexpr std::uint32_t kGameRace = 0x72C;

// In the race object: the address of the glare of the sun, flares and lamps,
// an object of the class with this table of functions. In the glare: how many
// times as strong as the course asks it is drawn, as a float.
constexpr std::uint32_t kRaceGlare = 0x3C;
constexpr std::uint32_t kGlareClass = 0x001A2E40;
constexpr std::uint32_t kGlareStrength = 0x50D8;
constexpr float kXboxGlareStrength = 2.0f;
constexpr float kPs2GlareStrength = 1.0f; // As the PS2 version sets it.

// In the glare: the glare of the sun, once for each of two frames of two players.
// Each starts with a byte that says whether it was drawn, so that the game asks
// the graphics chip how much of the sun was in view.
constexpr std::uint32_t kGlareSuns = 0x4040;
constexpr std::uint32_t kGlareSunSize = 0x420;
constexpr std::uint32_t kGlareSunCount = 4;

// In the race object: the address of the course's glare settings. Their first
// number says whether the course's sun has glare (0: it has none, as at
// night). Flares and lamps do not go by it.
constexpr std::uint32_t kRaceGlareSettings = 0x2C;

// The number of the course being raced (0 is Garibaldi).
constexpr std::uint32_t kCourse = 0x001DEC90;

// Set before the game starts and by the settings menu, on the window's thread.
std::atomic<bool> unlockEverything = false;
std::atomic<Snowfall> chosenSnowfall = Snowfall::kByChance;
std::atomic<bool> clearWeather = false;
std::atomic<SunGlare> chosenSunGlare = SunGlare::kXbox;

// Whether the game's own values were changed, so they can be put back. Only
// used by the game thread that holds the CPU.
bool unlockedEverything = false;
bool clearedWeather = false;

// The course whose sun had its glare switched off, and what its glare settings
// said before (0: none is switched off).
std::uint32_t sunlessCourse = 0;
std::uint32_t sunlessSettings = 0;
std::uint32_t sunBefore = 0;

// What the game rolled as it loaded the course being raced, and the race
// object it was for (0: none yet).
bool rolledSnow = false;
std::atomic<std::uint32_t> rolledForRace = 0; // Also read by the window's thread.

// Whether it snows in a race, by what the game rolled and what is chosen.
bool snowsIn(std::uint32_t race) {
    if (chosenSnowfall == Snowfall::kNever) {
        return false;
    }
    if (chosenSnowfall == Snowfall::kByChance) {
        return rolledSnow;
    }
    // The game never lets it snow in split screen.
    auto& memory = GameCall::memory();
    const std::uint32_t rules = memory.read32(race + kRaceRules);
    return rules != 0 && memory.read32(rules + kRulesPlayers) <= 1;
}

// The address of the race's glare, or 0 if there is none (yet).
std::uint32_t glareOf(std::uint32_t race) {
    auto& memory = GameCall::memory();
    const std::uint32_t glare = race != 0 ? memory.read32(race + kRaceGlare) : 0;
    return glare != 0 && memory.read32(glare) == kGlareClass ? glare : 0;
}

// The game leaves the sun's glare alone in thick fog, and never fills it in if a
// race starts that way. Once the fog clears it would ask about a sun it never
// drew, and crash. So the sun counts as not drawn until the game draws it.
void forgetDrawnSuns(std::uint32_t race) {
    const std::uint32_t glare = glareOf(race);
    for (std::uint32_t i = 0; glare != 0 && i < kGlareSunCount; ++i) {
        GameCall::memory().write8(glare + kGlareSuns + i * kGlareSunSize, 0);
    }
}

// Has the game set the course's fog again, after what it depends on changed.
void setCourseFogAgain(std::uint32_t drawing) {
    RetrickyRegisters before{};
    retricky_read_registers(&before);
    RetrickyRegisters registers = before;
    registers.ecx = drawing; // The object of a method.
    retricky_write_registers(&registers);
    retricky_call_guest_function(kSetCourseFog, nullptr, 0);
    retricky_write_registers(&before);
}

// Makes the race being run follow the choices for its snow and fog.
void applyWeather(std::uint32_t race, std::uint32_t drawing) {
    auto& memory = GameCall::memory();
    bool fogChanges = false;
    if (clearWeather != clearedWeather) {
        clearedWeather = clearWeather;
        memory.write32(kSnowfallFog,
                       std::bit_cast<std::uint32_t>(clearedWeather ? 0.0f : kGameSnowfallFog));
        fogChanges = true;
    }

    // The loading screen's frames come by while the game still sets up the race.
    // After a race that led straight to another, the new race can be at the
    // address of the old one, so the address alone does not tell them apart.
    if (race == 0 || memory.read32(race + kRaceFallingSnow) == 0) {
        rolledForRace = 0;
        return;
    }

    if (race != rolledForRace) {
        return; // Not rolled for yet.
    }

    const bool snows = snowsIn(race);
    if (snows != (memory.read8(race + kRaceSnows) != 0)) {
        memory.write8(race + kRaceSnows, snows ? 1 : 0);
        retricky::core::logInfo("main", snows ? "It starts snowing" : "It stops snowing");
        fogChanges = true;
    }

    if (fogChanges && drawing != 0) {
        forgetDrawnSuns(race);
        setCourseFogAgain(drawing);
    }
}

// Takes the glare of a race's sun away, or gives it back.
void showSunGlare(std::uint32_t race, bool shown) {
    auto& memory = GameCall::memory();

    const std::uint32_t settings = race != 0 ? memory.read32(race + kRaceGlareSettings) : 0;
    const std::uint32_t course = memory.read32(kCourse);
    if (settings != sunlessSettings || course != sunlessCourse) {
        sunBefore = 0; // Another race: the one before it is gone.
    }

    if (settings == 0) {
        return;
    }

    const std::uint32_t sun = memory.read32(settings);
    if (!shown && sun != 0) {
        sunlessCourse = course;
        sunlessSettings = settings;
        sunBefore = sun;
        memory.write32(settings, 0);
    } else if (shown && sun == 0 && sunBefore != 0) {
        memory.write32(settings, sunBefore);
        sunBefore = 0;
    }
}

void applySunGlare(std::uint32_t race) {
    const std::uint32_t glare = glareOf(race);
    if (glare == 0) {
        return;
    }
    const SunGlare chosen = chosenSunGlare;
    const float strength = chosen == SunGlare::kPs2 ? kPs2GlareStrength : kXboxGlareStrength;
    GameCall::memory().write32(glare + kGlareStrength, std::bit_cast<std::uint32_t>(strength));
    showSunGlare(race, chosen != SunGlare::kOff);
}

} // namespace

void setUnlockEverything(bool on) {
    unlockEverything = on;
}

void setClearWeather(bool on) {
    clearWeather = on;
}

void setSnowfall(Snowfall snowfall) {
    chosenSnowfall = snowfall;
}

void setSunGlare(SunGlare glare) {
    chosenSunGlare = glare;
}

void applySnowfall(std::uint32_t race) {
    auto& memory = GameCall::memory();
    rolledSnow = memory.read8(race + kRaceSnows) != 0;
    rolledForRace = race;
    const bool snows = snowsIn(race);
    memory.write8(race + kRaceSnows, snows ? 1 : 0);
    retricky::core::logInfo("main", "Course " + std::to_string(memory.read32(kCourse)) + ": " +
                                        (snows ? "snowing" : "not snowing") + " (the game rolled " +
                                        (rolledSnow ? "snow" : "no snow") + ")");
}

bool courseLoaded() {
    return rolledForRace != 0;
}

void applyEachFrame() {
    auto& memory = GameCall::memory();
    if (unlockEverything) {
        memory.write8(kUnlockEverything, 1);
        unlockedEverything = true;
    } else if (unlockedEverything) {
        memory.write8(kUnlockEverything, 0);
        unlockedEverything = false;
    }
    const std::uint32_t game = memory.read32(kGame);
    const std::uint32_t race = game != 0 ? memory.read32(game + kGameRace) : 0;
    applyWeather(race, game != 0 ? memory.read32(game + kGameDrawing) : 0);
    applySunGlare(race);
}

} // namespace game_cheats
