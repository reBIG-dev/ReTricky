# The benchmark

`benchmark.bat` in the dist folder (`retricky.exe --benchmark`) measures how
fast a PC draws the game with each setting. Start it and leave the PC alone:
it plays its own way into a race, pauses it, changes one setting after another
and closes by itself after about five minutes. Escape stops it early.

It writes `benchmark-report.txt` next to the game, with one line per test, saved
after each test:

| Column | Meaning |
|--------|---------|
| Picture | The size the game was drawn at |
| Frames/s | Pictures shown a second, on average |
| Slowest 1% | The frame rate during the slowest one in a hundred pictures: far below the average means stutter |
| Longest | The longest time from one picture to the next |
| Card works | How long the graphics card worked on each picture |
| Drawing | How long the window's thread took to hand it over |
| Waiting | How long that thread waited for the screen and the card |

Times are in milliseconds. Under each line is how much of the graphics card's
memory the game uses and, on NVIDIA cards, what `nvidia-smi` says about the
card at that moment. Keep the programs open that are usually open while
playing: they share the card with the game.

Most tests change one setting while everything else is as cheap to draw as
possible, without a frame rate limit, vertical sync or steady frame rate. The
last ones use the player's own settings, paused and with the race going on.

The benchmark uses the settings file only to read it, and it keeps its own
saves in `user-data/benchmark`, so the player's are not touched.
That folder is emptied at the start, so every run plays the same way.

## How it is built

`game/main/benchmark.cpp` holds the list of tests and runs on the window's
thread. It presses buttons through `game_input::playWith`, changes settings
through `applyChanges` as the settings menu does, and knows it is in a race
when the game has rolled for the course's weather (`game_cheats::courseLoaded`).
