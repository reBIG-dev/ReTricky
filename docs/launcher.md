# The launcher

`retricky-launcher` is the window you start ReTricky from. Its home screen has
the release notes and a menu (Play Game, Settings, Quit). Its settings screen
changes the game's settings file, `user-data/game.toml` (see
docs/game/settings.md), as soon as a setting is clicked. Play starts the game
with them and hides the launcher until the game closes.

The look: a dark see-through card on the left holding each screen, over a
background picture, with white text, the bold italic display font for titles
and an amber Play button. The window opens 16:9, at most two thirds of the
screen's height, and can be resized. The screens are laid out in `launcher/ui/launcher.rml` and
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

## Importing the disk

Without game-data (the files from the disc), the Play button says INSERT
DISK and leads to the Disk tab of the settings. There, "Import disc image..."
asks for the image of the player's own disc (.iso or .xiso). It is checked
to be the supported disc (SSX Tricky, Xbox, USA, by the SHA-256 of its
default.xbe), then its files are copied into `game-data.importing` with a
progress bar, and that folder is renamed to `game-data` once every file is in.
The home screen then shows PLAY GAME again. This is the same check and copy as
`rtinstall extract` (tools/iso). For now the game program itself still comes
from the build; building it from the imported disk is the next step of the
installer.

## Updates

When the launcher opens it asks GitHub for ReTricky's latest release
(`launcher/updater.cpp`). If it is newer than the launcher's own version and
has a zip for this system, a box at the top right offers it: "Update now"
downloads the zip, checks its SHA-256 against the one GitHub lists for it,
unpacks it and puts its files over the launcher's (files in use are renamed to
`*.old` and removed the next time the launcher opens); "Restart" then opens
the new launcher. game-data and user-data are never touched. Without a
network, or with no release, nothing shows.

To publish a release the launcher can install:

- Tag it with the version, such as `v0.2.0` (the version in the top
  CMakeLists.txt must match, so the new launcher knows it is up to date).
- Attach a zip per system, its name holding `windows`, `linux` or `macos`,
  such as `ReTricky-0.2.0-windows-x64.zip`, with the files as they should sit
  beside the launcher (a single top folder inside the zip is fine).
- GitHub can only be asked about releases of a public repository; while the
  repository is private the launcher simply finds none.

## The player's own art and quotes

Nothing from the game is shipped. The background is drawn by the launcher
itself (an orange sky with streaks and snowflakes). Anyone can make it look
like the mockups with files of their own in `user-data\theme`:

| File | Used for |
|------|----------|
| `backgrounds\*.png` | Fill the window instead of the drawn background, taking turns: a different one each time the launcher opens (`user-data\launcher.toml` remembers which is next) |
| `background.png` | Joins the turns too |
| `characters.png` | Stands at the bottom right, three quarters of the window high |
| `quotes.txt` | One quote per line; one is picked at random each start, such as `"I got the skills to pay the bills!" ~Mac Fraser` |
| `display.ttf`, `body.ttf`, `body-bold.ttf` | The fonts for titles, for the rest, and for bold text |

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
- `launcher/disk_importer.cpp`: checks and copies the disc image.
- `launcher/updater.cpp`: finds, downloads and installs updates.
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
other tabs from the mockups (Graphics, Audio, Launcher), building the game
from the imported disk, mods, Discord, and the icons at the top right.
