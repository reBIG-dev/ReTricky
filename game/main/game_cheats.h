// Values in the game's memory that ReTricky's options change: the game's own
// cheats, which it otherwise switches on with button codes on the title
// screen, and the thickness of its fog.

#pragma once

#include <cstdint>

namespace game_cheats {

// The game's "Unlock everything" cheat: every track, rider, outfit and board
// can be picked. The game only checks it while choosing, so nothing is written
// into the save: turning it off again brings back the save's own unlocks.
void setUnlockEverything(bool on);

// Clear weather, as on the PS2: no thick fog on the courses where it snows, so
// the sky and the far mountains show. The snow still falls. Off is the Xbox's
// own weather. See "Weather" in docs/graphics/3d-drawing.md.
void setClearWeather(bool on);

// When it snows during a race. The game rolls for it as it loads a course: a
// chance of 2 to 5 in 100 on some courses, and none on others.
enum class Snowfall {
    kByChance, // As the game rolls.
    kAlways,   // Every time, on every course (but not in split screen).
    kNever,
};
void setSnowfall(Snowfall snowfall);

// The sun's glare. The PS2 version draws the same glare as the Xbox's, at half
// the strength. See "The glare of the sun, flares and lamps" in
// docs/graphics/3d-drawing.md.
enum class SunGlare {
    kXbox,
    kPs2,
    kOff,
};
void setSunGlare(SunGlare glare);

// Called while the game sets up a course, right after it rolled for snow, with
// the address of its race object, which holds the result. Changes the result
// to what setSnowfall asks. (Asked for later, it changes during the race.)
void applySnowfall(std::uint32_t race);

// Whether a course is loaded: from the end of the menus to the end of the race.
// Called by any thread.
bool courseLoaded();

// Called once a frame by the game's thread, to keep what is switched on set in
// the game's memory.
void applyEachFrame();

} // namespace game_cheats
