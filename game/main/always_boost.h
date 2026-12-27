// The Always Boost cheat: the boost bar of the players' own riders never runs
// out, so they can boost for as long as the button is held.
//
// Unlike Always TRICKY it lights no letters and does not start Tricky mode.
// Rivals use up their boost as usual, and nothing is saved. See
// docs/game/cheats.md.

#pragma once

namespace always_boost {

// Can be changed while racing. Switched off, what is left in the boost bar is
// used up as usual.
void setOn(bool on);

// Called once a frame by the game's thread.
void applyEachFrame();

} // namespace always_boost
