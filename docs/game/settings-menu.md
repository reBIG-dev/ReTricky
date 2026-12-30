# The settings menu in the game

F1 opens a menu over the game with every setting the launcher has, on the same
tabs:

| Tab | What is on it |
|-----|---------------|
| Display | Window Settings: the window, the screen's shape and the frame rate. HUD Settings: the race HUD, on or off, its shape and size, and its countdown, score and timer. Other: the cinematic black bars |
| Graphics | Performance, Texture Replacement (menus, text, texture pack and title screen), Visuals/Environment (sun, snow and weather), and Other: sharper textures and soft shadows |
| Gameplay | The camera presets and the cheats |
| Controls | The button that goes back in the menus, and every key and button |
| Misc | Discord, the intro videos, the frame rate, and buttons that open the folders with screenshots, saved games and logs |
| Presets | Three sets of all the settings, to save, load and delete |

Saved games opens `user-data/harddisk/partition1/UDATA/45410004`, where the game keeps
its saves, each in a folder of its own. The other folders in `harddisk` stand for the
rest of the Xbox's hard disk.

At both ends of the tabs are the shoulder buttons that turn them, as they look on the
chosen controller. A change
shows at once, so two choices can be compared on the spot. The game keeps
running, but it does not get the keys and buttons until the menu is closed and
everything has been let go of.

| Key | Controller | What it does |
|-----|------------|--------------|
| F1 | | Opens and closes the menu |
| Up and down | D-pad | Chooses a setting |
| Left and right | D-pad | Changes it |
| Space | A | The next choice, or opens the folder |
| Tab, Page Up, Page Down | Shoulder buttons | The next or previous tab |
| Enter | Start | Saves the settings to `user-data/game.toml` |
| Backspace | | Goes back to the saved settings |
| Escape | B, Y | Closes the menu |
| F2 | | Saves a screenshot, with the menu open or closed |

The mouse works too: click a tab or a setting's arrows, or turn the wheel. Changes
that are not saved last until the game closes. A setting that does nothing
with the others as they are, such as Shadow Softness without Soft Shadows or Timer
without the Race HUD, is greyed out.

## The Controls tab

The Controls tab has the controller button and the key for everything on the
controller, by the names on the chosen one.

The first row says which button goes back in the menus (docs/game/menu-buttons.md).
The next one chooses the controller profile: which controller is shown, here and in
the game (see docs/launcher.md).

- **Up and down** choose a control, **left and right** the controller or the keyboard.
- **Space** or **A** waits five seconds for the new key or button. If another control
  used it, the two swap.
- **Delete**, or **X** on the controller, leaves the control without one.
- **Enter** saves, **Backspace** goes back to what was saved.

A change works as soon as the menu is closed.

## The Presets tab

A preset holds every setting of every tab, the controls too. There are three, for example
one for each screen or controller.

Up and down choose a preset, left and right its Load, Save or Delete button, and Space or A
presses it. The word beside the name says whether the preset is empty, saved or in use (the
same as the settings now).

- **Save** keeps the settings as they are now. On a preset with other settings it asks
  "Replace?"; press again to replace them.
- **Load** changes the game to the preset's settings at once. Like any change in the menu
  that lasts until the game closes, unless Enter saves it; Backspace goes back to what was
  saved.
- **Delete** empties the preset. It asks "Delete?"; press again to delete it. The settings in
  use stay as they are.

The presets are `user-data/presets/preset-1.toml` to `preset-3.toml`, written like
`game.toml`, so one can be copied to another PC. The code that reads and writes them is
`settings/src/presets.cpp`, shared with the launcher.

## The frame rate

With "Show Frame Rate" on the Misc tab, the top left corner of the window shows how many
different pictures were shown in the last half second, as a number a second
(`game/main/frame_counter.h`). While the menu is open the number is at its bottom right
instead. Screenshots leave it out.

## The intro videos

"Skip Intro Videos" on the Misc tab goes past EA BIG and the intro when the game starts
(`game/main/intro_videos.cpp`).

The game keeps why it shows its menus at `0x001DF3F4`: 1 when it has just started, 2 when the
player comes back to them. Its function at `0x0007C970` plays the videos for a 1 and goes to
the title screen for a 2, so ReTricky turns the 1 into a 2 just before. The intro still plays
when the title screen is left alone for a while.

## Screenshots

F2 saves what the window shows as a PNG file in `user-data/screenshots`,
without the menu and without the black bars beside the picture. With the menu
open, the name ends in the chosen setting and its value, such as
`2026-12-23_15-42-10-250_snow-look-ps2.png`, so pictures that compare the
choices of a setting are easy to tell apart.

## How it is built

- `settings/src/setting_list.cpp`: the list of settings, shared with the
  launcher. A setting added there appears in both.
- `settings/src/players_files.cpp`: finds the texture packs and pictures that some rows offer.
  The menu looks again each time it is opened.
- `game/main/settings_menu.cpp`: the menu. It is drawn with SDL's simple
  renderer and built-in font into a picture of its own, which
  `gpu_drawer.cpp` copies over the finished frame.
- `game/main/live_settings.cpp`: hands a changed setting to the part of the
  game that uses it. A new setting needs a line here to change while playing.
- `game/main/screen_shape.h`: tells the game's own renderer when the screen's
  shape changes, which it otherwise only hears when it starts.
- `setGameListens` in `game/main/game_input.cpp`: keeps the menu's keys from
  reaching the game.
