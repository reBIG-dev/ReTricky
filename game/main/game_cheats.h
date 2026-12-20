// The game's own cheats, switched on with ReTricky's options instead of with
// button codes on the title screen.

#pragma once

namespace game_cheats {

// The game's "Unlock everything" cheat: every track, rider, outfit and board
// can be picked. The game only checks it while choosing, so nothing is written
// into the save: turning it off again brings back the save's own unlocks.
void setUnlockEverything(bool on);

// Called once a frame, to keep the cheats that are switched on set in the
// game's memory.
void applyEachFrame();

} // namespace game_cheats
