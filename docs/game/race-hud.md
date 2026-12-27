# The race HUD

Under **HUD Settings** on the Display tab (in the launcher, or F1 in the game), the race HUD can
be switched off, as a whole or only a part of it:

| Setting | What it is about |
|---------|------------------|
| Race HUD | Everything below, and your place, the course bar, the speed, the TRICKY meter and the names of tricks |
| Countdown | The numbers and GO at the start |
| Score | The score at the top right, and the points of each trick |
| Timer | The time of the race, or the time that is left, and the differences at the checkpoints |

Without the Race HUD the other rows are greyed out. The pause menu, the tips, the results and
the title BROKEN STATS ENABLED (see cheats.md) always show. Nothing in the race itself
changes: the time and the score still count.

Its shape and size are about where the pieces go on the screen: see "The HUD" in
docs/graphics/3d-drawing.md.

## How it works

`game/main/hud_parts.cpp` changes a few numbers in the game's memory once a frame.

The game's main object (its address is at `0x001E3C7C`) has the address of the race at `+0x72C`,
and that has the one of an object that manages what is drawn over the race at `+0x38`. It holds
19 overlays, whose addresses start at `+0x10`. An overlay is only updated and drawn while the
number at its own `+0x10` is not 0.

The first overlay is the race HUD. It keeps three lists of the parts it shows, at `+0x100`,
`+0x104` and `+0x108`, with a bit for each part. The game fills them when a race of some mode
starts, and copies one of them to `+0xFC` each frame (`0x000C38F0`). ReTricky takes the bits of
what is switched off out of all three, and puts them back when it is switched on again:

| Bits | Part |
|------|------|
| `0x1` | The time |
| `0x8` | The score |
| `0x100`, `0x200`, `0x400`, `0x800` | The course bar, the place, the laps and the speed |
| `0x1000`, `0x2000`, `0x4000` | The meters |
| `0x10000` | The box with a trick's points, which flies to the score |
| `0x20000` | The names of tricks |
| `0x100000` | The multiplier, such as X2 |
| `0x400000` | CHECKPOINT or TIME BONUS, with the difference in time |
| `0x800000` | The last ten seconds |
| `0x1000000` | The goal for a medal |
| `0x4000000`, `0x8000000` | The points of a combo and of big air |
| `0x10000000` | KNOCKDOWN! |
| `0x20000000` | The time that is left |

The countdown is the fifth overlay. Switched off, it goes on without being drawn: the
address of its drawing function, at `0x0019C5B8`, is that of a function that does nothing
(`0x000B5C10`) in place of its own (`0x000CB230`). Keeping its `+0x10` at 0 is not enough:
the game draws it in the frame that starts it, so its first number would flash.
