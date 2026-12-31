# Grabs and boosting

A rider has 15 grabs: one for each way to hold L1, L2, R1 and R2. That is how the
PS2 version works. The Xbox version has the same 15 for every rider, with the
same numbers in the same table, but the original Xbox controller had no L1 and R1,
so there the buttons reach only seven of them.

`game/main/shoulder_grabs.cpp` gives the game the PS2's buttons for all 15, for every
controller profile. The Xbox's White and Black are L1 and R1.

| Name in the game | PS2 version | Xbox version |
|------------------|-------------|--------------|
| easyA | L2 | Left trigger |
| easyB | R1 | Y |
| easyC | R2 | Right trigger |
| easyD | L1 | Both triggers |
| medA | R1 + R2 | Y + right trigger |
| medB | L1 + L2 | Y + left trigger |
| medC | L1 + R2 | |
| medD | L2 + R2 | |
| medE | L1 + R1 | |
| medF | L2 + R1 | |
| hardA | L1 + R1 + R2 | |
| hardB | L2 + R1 + R2 | |
| hardC | L1 + L2 + R1 | |
| hardD | L1 + L2 + R2 | |
| hardE | All four | Y + both triggers |

This changes what the two triggers together do: in the PS2 version that is medD,
and easyD is L1. Boost or tweak can be held with any of them.

Black was the modifier for late tricks with the left stick, and Y a grab. The
modifier is now Triangle (Y), which does nothing while riding in the PS2 version.

The modifier only adds the left stick: the D-pad does late tricks with and without it. The
function at 0x0001F5B0 starts one. With the modifier (bit 0x400 of what the rider is told to do) it
takes the direction of the spin and flip, from the D-pad or the left stick, and without it that of
`LateSpin` and `LateFlip`, which `btnmap0.dat` has on the D-pad only. So while Triangle is chosen
to change the camera (docs/game/camera-presets.md), it is no modifier: what it did is then on a
button number that no controller has, until another button is chosen.

These are the default buttons; the Controls tab can put any of them elsewhere, and
the keyboard follows.

## Boosting and tweaking

The Xbox version boosts and tweaks with both X and B, so its uber trick prompts say
"X or B". The PS2 version has one button for it (`Boost` and `Tweak` in its
`btnmap0.dat`), Square, and so has ReTricky: Circle (B) does nothing while riding.

## On each controller

The buttons go by their place, so everything is under the same finger:

| | PS2 | Xbox, Xbox 360 | GameCube | Switch |
|---|-----|------|----------|--------|
| Jump | Cross | A | A | B |
| Boost and tweak | Square | X | B | Y |
| Modifier for late tricks | Triangle | Y | Y | X |
| Grabs | L1, R1, L2, R2 | LB (White), RB (Black), LT, RT | Z, L, R | L, R, ZL, ZR |
| Back on the course | Select | Back | | Minus |

A GameCube controller has no left bumper and no Select, so these need another button
from the Controls tab.

The prompts and lessons follow by themselves. Which grab an uber trick prompt asks
for depends on the rider: it is the same in both versions (the last five of each
rider's 30 entries in `data/tutorial/trickdef.dat`). Configure Controller and Basic
Controls have the text "tweak/boost" twice, numbers 3219 and 3221 in
`american.loc`; the first is emptied in the game's memory.

## Where the game keeps them

Found in the Xbox version's code; the PS2's buttons are from its
`data/config/btnmap0.dat`.

- `btnmap0.dat` and `btnmap1.dat` name the buttons of each grab. They are read by
  0x000A8C50 when a rider with a player is set up (0x0005B650).
- 0x001B65E0 has the table that turns a combination into a rider's grab: 36 rows
  of 15 entries of 16 bytes, starting with the grab's number.
- The rider list, at +0x1C of the race object, has the number of players at +0x7C,
  the address of each one's buttons from +0x6C and of the rider from +0x8C.
- In the buttons, +0x8 has what must be pressed for each action, +0xAC what is
  looked at, and +0x1D0 what the lessons show. The function at 0x000A8490 says
  whether a grab's buttons are held: exactly those, out of the ones looked at.
- The rider's grab at the moment is at +0xAA0 of the rider, 26 for none.
- Boost is action 0x1D and tweak 0x20 in those lists.
- In the tutorial, "show me" plays recorded buttons (`data/tutorial/*.big`), which
  are the Xbox's. The game loads the recording and swaps in the Xbox's list
  (0x000580F0), and puts the player's back afterwards (0x00056310).

  ReTricky changes both the list and the recording to the PS2's, so that the marks
  on the controller are right. The recording is at +0x458 of the lessons: the
  number of pictures at +0x4, then 0x2C bytes for each, with the buttons held at
  +0x24 and +0x28.

## Checked

Linux VM, 2026-12-24, in a race on the Xbox and GC Alt profiles, with scripted buttons
and the rider sent up into the air: each of the 15 combinations gave the grab in the
table, and Y none. In the tutorial's trick lesson, "show me" did its grab and the
lesson showed R1. The uber trick prompts showed one button to tweak with.
`tests/unit/game/shoulder_grabs_test.cpp` covers the rest. L1 and R1 were confirmed on Windows.
