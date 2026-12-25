// The Always TRICKY cheat: all six letters of TRICKY are lit, so a player can
// boost without end and do uber tricks at every jump.
//
// In the game a rider earns a letter with each uber trick landed. From the
// sixth on, the game keeps the rider's boost bar full and Tricky mode on for
// the rest of the race. This gives the players' own riders the letters they
// miss as they leave the start, but not their rivals. Nothing is saved. See
// docs/game/cheats.md.

#pragma once

namespace always_tricky {

// Can be changed while racing. Switched off, only the letters the player earned
// stay lit, and what is left in the boost bar is used up as usual.
void setOn(bool on);

// Called once a frame by the game's thread.
void applyEachFrame();

} // namespace always_tricky
