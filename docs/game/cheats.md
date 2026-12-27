# The game's cheats

SSX Tricky has cheats that are switched on with button codes on the title
screen. Each one is a byte in the game's memory that the code flips; the
game's debug text names them ("Cheat: Unlock everything" and others).

| Byte | Cheat |
|------|-------|
| 0x001E13A8 | Unlock everything |
| 0x001E13AB | Max attrib (every rider's stats at their highest) |

While "Unlock everything" is set, the functions that decide whether a track,
rider, outfit or board can be picked (0x00068C00, 0x00068C30, 0x0006A290
and 0x0006A2F0) all answer yes. The byte is not part of the save, so the
save's own unlocks come back when it is off. The button code is compared at
0x00082B9D with the 12 words at 0x001B9AF8.

## In ReTricky

`retricky --unlock-everything` (or `start-retricky-unlocked.bat` in the dist
folder) sets the byte once a frame (game/main/game_cheats.cpp). This is for
testing; the Unlock everything setting does the same.

The settings are together under Cheats on the Gameplay tab, in the launcher and in
the game's own menu (F1). Full stats can only be chosen with Unlock everything
on, and Broken stats only with Full stats on. Always TRICKY and Always Boost
work by themselves.

| Setting | In game.toml | Command line |
|---------|--------------|--------------|
| Unlock everything | `game.unlock_everything` | `--unlock-everything` |
| Unlock full stats | `game.full_stats` | `--full-stats` |
| Unlock broken stats | `game.broken_stats` (0 for off, or 65 to 500 stat points) | `--broken-stats 150` |
| Always TRICKY | `game.always_tricky` | `--always-tricky` |
| Always Boost | `game.always_boost` | `--always-boost` |

While the riders have broken stats, BROKEN STATS ENABLED stands in red at the top of
the screen, from the moment a course has loaded until the race ends, also in the pause
menu (game/main/cheat_title.cpp). It shows what is really in use, not the switch: a
change during a race counts after Restart or from the next race, and so does the title.

ReTricky draws it with the game's own large letters, data/fonts/title.ffn, or the
player's version of them. It is as large as the race HUD is set to be.

Anything else that ReTricky draws at the top must stay below the title while it shows;
`cheat_title::bottom()` says where that is. Nothing does so yet.

## Always TRICKY

A player can boost all the time and do an uber trick at every jump. This is not
one of the game's own cheats (game/main/always_tricky.cpp).

In the game's object for a rider in a race are the boost bar (0 to 1, at
+0x1C), the seconds left of Tricky mode (at +0x24, 0 when it is off) and the
letters of TRICKY (at +0x56A8, a count of the uber tricks landed that goes on
past six):

- Filling the bar gives 20 seconds of Tricky mode, starts its music and has the
  announcer say so (0x000329E0). While the rider is in the air it does not end.
- A trick in the air becomes an uber trick if there is any Tricky mode left
  (0x0003A1C5).
- Boosting empties the bar in about 22 seconds (0x00032D00). Landing or crashing
  an uber trick ends Tricky mode and leaves at most two thirds of the bar
  (0x000349E0).
- With six letters or more neither happens: the game keeps the bar full and
  Tricky mode on (0x00032B30).

So as a player's rider leaves the start, ReTricky lights the letters that are
missing, and fills the bar once with the game's own function for the music and
the announcer. After each uber trick landed it starts the music again. Rivals
earn their letters as usual. Switched off during a race, the letters it lit go
out and the ones the player earned stay.

Checked on Garibaldi (Linux VM, 2026-12-24, scripted): the letters are lit as
the race starts, boosting never empties the bar, and every trick in the air is an
uber trick, also after a crash. Without the cheat the same buttons gave no boost
and ordinary tricks.

## Always Boost

A player can boost for as long as the button is held. Once a frame ReTricky fills the
boost bar of the players' riders, straight in memory (game/main/always_boost.cpp).
The game's own function for that (0x000329E0) would start Tricky mode as well.

No letters are lit. With a full bar the next trick landed starts Tricky mode, as it
does without the cheat, and landing an uber trick earns a letter as usual. Switched off
during a race, what is left in the bar is used up as usual.

Checked on Garibaldi (Linux VM, 2026-12-27, scripted): with the button held the bar
stays full, and after switching the cheat off it runs out as usual.

## Riders' stats

A rider has 16 detailed stats in percent. Four averages of some of them are the
stats on the bars: Edging, Speed, Stability and Tricks (the table at 0x001B87A8
says which detailed stats belong to which).

- **The limit.** Each rider has a highest value of their own for each stat, 80
  to 99 percent, in the table of riders (0x001B53F0, 0x38 bytes a rider, the
  four limits at +0x1C).
- **The bars** show 0.4 times that percentage, plus a tenth of the board's
  points (0 to 90). So a rider's limit reads as 32 to 40, or up to 49 with the
  best board. 100 percent is 50 (0x0006AC70).
- **In a race** 0.8 times the rider's stat and 0.2 times the board's points
  make up the stat. With Max attrib on it is the rider's limit, whatever the
  board. The result is stored as a byte, 255 for 100 percent, so there is no
  room above that: 125 percent would wrap round to a low stat (0x00072BD0 for
  players, 0x00072F90 for rivals).

**Full stats** is Max attrib, with one difference: the game's own cheat also
gives the rivals their highest stats, and ReTricky's does not. ReTricky
switches the byte off while the game sets up a rival.

**Broken stats** is a slider from 65 to 500 stat points, as the bars count them:
50 points are 100 percent. It raises the rider's limits to 100 percent while the
game sets up a player's rider, and puts them back right after. The 40 to 60 points
that older settings can have count as 65.

A limit that is higher already stays. They must not stay raised, because the game
also limits the points a player earns by them (0x00074B90), and those are saved.
A bar longer than 50 runs off its panel, so past that the bars stay as they are
and only the numbers beside them go on.

What goes past 100 percent does not fit in the stat's byte. So it is added where
the riding code reads the byte: `RIDER_STAT_READS` in tools/lifter/lift.py lists
those reads, and the translated code calls `retricky_rider_stat` for them.

For a player's rider with a stat at 100 percent it answers with up to 2550
instead of 255, which is 1000 percent. Five formulas turn against the rider
before that, and stop earlier: drag that grows with the speed squared at 400
percent, drag on the snow at 230, how much a crooked landing counts at 195, how
much of a spin is kept at 200, and the speed lost by carving at 100.

Stats alone hardly make a rider faster, because the game holds every rider to the
same speeds: the speed a rider pushes towards (by kind of snow, read at
0x00027096), and a highest speed of 100 to 120 km/h, depending on the boost bar
(0x00036E07) and in the air (0x0003BF1C).

`RIDER_SPEEDS` in lift.py sends those through `retricky_rider_speed`, which raises
them evenly from 50 points on, to 2.5 times as much at 200, and then more slowly to
3.5 times (420 km/h) at 500. The grip of the edge goes up by the same factor on top.

More than that breaks the game: in scripted races on Garibaldi at 500 points, with 4,
4.5 and 5.5 times the speed, riders flew out of the course and fell for up to half a
minute before the game put them back. With 3.5 times that happened in none of four
races (Linux VM, 2026-12-27).

Neither changes the save. With Max attrib on, the game leaves no points to spend on
the stats screen; the player's own points are back when it is off. A change during a
race counts from the next one or after Restart.

For that the game only puts the riders back at the start (0x00034E80), so ReTricky
then has it work out the players' stats again (0x00072BD0). The game leaves the cheat
out in one of its modes (number 6 at 0x001DEC94; not yet known which).

The code is in game/main/rider_stats.cpp.

### What the stats do

Every formula has a value for 0 percent and one for 100, and a detailed stat
picks a point between them (or, past 100 percent, beyond them). The numbers are
from the game's code. What they are for is worked out from the code around them,
and only speed and turning were measured.

| Stat | Where | What it changes | 0% | 100% | At 200 points | At 500 points |
|------|-------|-----------------|----|------|---------------|---------------|
| Speed | 0x00027136 | Push towards the speed the rider aims for | 0.74 | 1.02 | 1.85 | 3.51 |
| Speed | 0x000272C5 | Drag that grows with the speed squared | 1.28 | 0.99 | 0.12 | 0.12 |
| Speed | 0x00027319 | Drag on the snow | 1.06 | 0.76 | 0.36 | 0.36 |
| Edging | 0x000275DC | Sideways grip of the edge | 0.00 | 1.14 | 11.41 | 39.9 |
| Edging | 0x0002728D | Speed lost by carving | 0.62 | 1.53 | 1.53 | 1.53 |
| Stability | 0x0003C5A6 | How much a crooked landing counts | 2.04 | 1.00 | 0.02 | 0.02 |
| Stability | 0x0003191D | Weight when riders bump into each other | 0.80 | 2.94 | 9.38 | 22.3 |
| Tricks | 0x0001F750 | How fast a spin starts | 0.54 | 1.22 | 3.24 | 7.29 |
| Tricks | 0x0003A3A3 | How fast tricks play | 0.78 | 1.59 | 4.01 | 8.84 |
| Tricks | 0x000329F6 | How fast the boost bar fills | 0.98 | 1.34 | 2.42 | 4.57 |

The two Speed values at 0x00027136 and 0x00027319 have a second pair for one
kind of board.

Measured on the start of Garibaldi (Linux VM, 2026-12-24, Eddie on his first
board, one run each with the same input and the rivals held still), highest speed
leaning forward before the first bend: 70 km/h with the cheats off, with full
stats and at 50 points, 96 at 100 points and 159 at 200.

Further down the course a rider with 200 points reached 300 km/h, where the game
stops at 120. At that speed turns are wider, even with the extra grip.
