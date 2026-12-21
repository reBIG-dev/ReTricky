# The launcher

`retricky-launcher` is the window you start ReTricky from. Its home screen has
the release notes and a menu (Play Game, Settings, Quit). Its settings screen
changes the game's settings file, `user-data/game.toml` (see
docs/game/settings.md), as soon as a setting is clicked. Play starts the game
with them and hides the launcher until the game closes.

The look follows the mockups: orange, bold italic text with a blue outline,
see-through panels. The screens are laid out in `launcher/ui/launcher.rml` and
styled in `launcher/ui/launcher.rcss`, so they can be changed without touching
the code.

## Where things are

The launcher expects the dist folder's layout, as `build-game.bat` makes it:

```
retricky-launcher.exe   the launcher
retricky.exe            the game
launcher\               the launcher's screens and the ReTricky logo
game-data\              the files from your disc
user-data\              saves, game.toml, and the theme folder
release-notes.txt       shown in the Release Notes panel (latest changes)
licences\               licences of the libraries the launcher is built with
```

## The player's own art and quotes

Nothing from the game is shipped. The background is drawn by the launcher
itself (an orange sky with streaks and snowflakes). Anyone can make it look
like the mockups with files of their own in `user-data\theme`:

| File | Used for |
|------|----------|
| `background.png` | Fills the window instead of the drawn background |
| `characters.png` | Stands at the bottom right, three quarters of the window high |
| `quotes.txt` | One quote per line; one is picked at random each start, such as `"I got the skills to pay the bills!" ~Mac Fraser` |
| `display.ttf`, `body.ttf` | The fonts for titles and buttons, and for the rest |

Without fonts in the theme folder, the computer's own are used: Arial on
Windows and macOS, Liberation Sans or DejaVu Sans on Linux.

## How it is built

- `launcher/main.cpp`: the window, the loop and the command line
  (`--page settings` opens on the settings screen, `--screenshot <file.bmp>`
  saves one frame and closes, for checking the look).
- `launcher/launcher_screens.cpp`: what the screens show and what their
  clicks do. Each setting is described once there: its name, its note and
  its choices.
- `launcher/game_starter.cpp`: starts the game and notices when it closes.
- `launcher/launcher_art.cpp`, `launcher/launcher_fonts.cpp`: the background
  and the fonts.
- `launcher/rml_sdl_renderer.cpp`, `launcher/rml_sdl_system.cpp`: connect
  RmlUi to SDL's 2D renderer, the clock and the mouse.

RmlUi and FreeType are downloaded and built with it (`cmake/RmlUi.cmake`).

Portions of this software are copyright © 2024 The FreeType Project
(www.freetype.org). All rights reserved.

## Not done yet

The settings screen has the Display and Game tabs for what the game can do
today. Still to come: controller and keyboard control of the launcher, the
other tabs from the mockups (Graphics, Audio, Launcher), first-run install
from the disc image, mods, Discord, and the icons at the top right.
