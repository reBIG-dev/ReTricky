// Leaves parts of the race HUD out: the countdown to the start, the score, the timer,
// or all of it.
//
// The game keeps a list of what its race HUD shows, as it differs from mode to mode.
// This takes parts off that list while they are switched off. The pause menu, the tips
// and the results are not on it, and always show. See docs/game/race-hud.md.
#pragma once

namespace hud_parts {

struct Shown {
    bool any = true; // Without this, none of the parts are.
    bool countdown = true;
    bool score = true; // With the points of each trick.
    bool timer = true; // With the differences in time at the checkpoints.

    bool operator==(const Shown&) const = default;
};

// Can be changed while racing.
void setShown(const Shown& shown);

// Called once a frame by the game's thread.
void applyEachFrame();

} // namespace hud_parts
