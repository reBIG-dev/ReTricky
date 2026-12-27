// The Full stats and Broken stats cheats: riders with their Edging, Speed,
// Stability and Tricks as high as they go, without spending any points.
//
// Full stats is the game's own "Max attrib" cheat. Every rider has a highest
// value of their own for each stat, 80 to 99 percent, and the cheat gives them
// that. Broken stats gives 65 to 500 points instead, or the rider's highest
// where that is more. 50 points are 100 percent, which no rider reaches in the
// game. Past it the game has no room, as it keeps a stat in one byte that 100
// percent fills. So the byte stays at 100 percent, and the rest is added each
// time the game reads it to work out how a rider rides. The game also holds
// every rider to the same highest speeds; broken stats raises those too.
//
// Both leave the player's save alone, and only the players' own riders get
// them, not their rivals. See docs/game/cheats.md.

#pragma once

namespace rider_stats {

// A rider's stats are set as the game sets up a race. A change while racing counts
// once the riders stand at the start again: after a restart, or in the next race.
void setFullStats(bool on);
// In stat points, or 0 for off. Only does something with full stats on.
void setBrokenStats(int points);
// Whether the players' riders have broken stats in the race being run, whatever is
// switched on for later. Call on the game's thread.
bool raceHasBrokenStats();

// Called once a frame by the game's thread, to keep what is switched on set in
// the game's memory.
void applyEachFrame();

} // namespace rider_stats

extern "C" {
// lifted_code_bridge.c calls this as the game puts a rider at the start: before a race,
// and again after "Restart".
void retricky_rider_put_at_start(void);
}
