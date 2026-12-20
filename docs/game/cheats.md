# The game's cheats

SSX Tricky has cheats that are switched on with button codes on the title
screen. Each one is a byte in the game's memory that the code flips; the
game's debug text names them ("Cheat: Unlock everything" and others).

| Byte | Cheat |
|------|-------|
| 0x001E13A8 | Unlock everything |

While "Unlock everything" is set, the functions that decide whether a track,
rider, outfit or board can be picked (0x00068C00, 0x00068C30, 0x0006A290
and 0x0006A2F0) all answer yes. The byte is not part of the save, so the
save's own unlocks come back when it is off. The button code is compared at
0x00082B9D with the 12 words at 0x001B9AF8.

## In ReTricky

`retricky --unlock-everything` (or `start-retricky-unlocked.bat` in the dist
folder) sets the byte once a frame (game/main/game_cheats.cpp). This is for
testing now; the launcher's Unlock all setting (see
docs/phase0/05a-settings-architecture.md) will use it later.
