# The launcher

`retricky-launcher` is the window you start ReTricky from. Its home screen has
the release notes and a menu (Play Game, Settings, Quit). Its settings screen
changes the game's settings; Save writes them to the settings file,
`user-data/game.toml` (see docs/game/settings.md), and Play saves them too
before starting the game. The launcher hides until the game closes.

The settings screen has three tabs: Display (display mode, render scale,
field of view, screen and HUD shape, HUD size and the rest), Game (unlock
everything, and the disk import) and Controls (the keys and controller
buttons the game uses). Number settings are sliders.

## Keys and controllers

The launcher works without a mouse:

| Keyboard | Controller | Does |
|----------|------------|------|
| Arrow keys | D-pad or left stick | Move between buttons and rows; left and right change a setting |
| Enter, Space | A, Start | Press the chosen button |
| Escape, Backspace | B | Back to the home screen |
| Page Up / Page Down, Tab | Left / right shoulder | Previous / next settings tab |

The first key or button only shows which button is chosen (with an amber
frame). Moving the mouse hides the frame again. This is in
`launcher/launcher_input.cpp`.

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
launcher\               the launcher's screens, the ReTricky logo and links.txt
game-data\              the files from your disc
user-data\              saves, game.toml, and the theme folder
release-notes.txt       shown in the Release Notes panel (latest changes)
licences\               licences of the libraries the launcher is built with
```

## Importing the disk

Without game-data (the files from the disc), the Play button says INSERT
DISK and leads to the Game tab of the settings. There, "Import disc image..."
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

## Site buttons

The buttons at the bottom right of the home screen (TrickyHUB, Slopesmith,
Discord) come from `launcher\links.txt`, one site per line:

```
Discord = https://discord.gg/TQJJsWuSwu
```

A click opens the address in the player's web browser. Only `https://`
addresses are used, and a line starting with `#` is hidden. The GitHub line is
hidden while the repository is private. The file can be edited without a new
build; its source is `launcher/ui/links.txt`.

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
| `settings.ttf` | The settings screen's font |

Without fonts in the theme folder, the computer's own are used: Arial on
Windows and macOS, Liberation Sans or DejaVu Sans on Linux.

The settings screen is written in the game's own menu lettering, the one
thing the launcher takes from the game: `assets/fonts/menu-font.ttf`, copied
to the launcher folder. It was made from the game's `data\fonts\menu.ffn`
with `tools/fonts` (`ffn-to-ttf menu.ffn menu-font.ttf`), each pixel a small
square so the letters keep their blocky look at any size. A `settings.ttf` in
the theme folder is used instead if there is one.

The launcher's icon is the ReTricky snowflake, `assets/branding/retricky-icon.ico`
(the program in Explorer, through `launcher/retricky-launcher.rc`) and
`retricky-icon.png` (the window, copied to the launcher folder).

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
- `launcher/launcher_input.cpp`: keys and controllers.
- `launcher/launcher_art.cpp`, `launcher/launcher_fonts.cpp`: the background
  and the fonts.
- `launcher/rml_sdl_renderer.cpp`, `launcher/rml_sdl_system.cpp`: connect
  RmlUi to SDL's 2D renderer, the clock and the mouse.

RmlUi and FreeType are downloaded and built with it (`cmake/RmlUi.cmake`).

Portions of this software are copyright © 2024 The FreeType Project
(www.freetype.org). All rights reserved.

## Not done yet

Still to come: changing the keys and buttons on the Controls tab, an Audio
tab, building the game from the imported disk, mods (from TrickyHUB) and
Discord.
