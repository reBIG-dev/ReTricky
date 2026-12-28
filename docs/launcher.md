# The launcher

`retricky-launcher` is the window you start ReTricky from.

A dark bar along the top is always there: the tabs (Home, Community, Mods, Settings)
on the left, the ReTricky logo in the middle and the site buttons on the right.

The home screen shows the background picture with the What's New box, Start Game and
Quit on the left.

The settings screen changes the game's settings. Save writes them to the settings file,
`user-data/game.toml` (see docs/game/settings.md), and Start Game saves them too before
starting the game. The launcher hides until the game closes.

## The Community screen

The wide panel has TrickyHub's mods for ReTricky, up to the 100 newest. The buttons above them choose a
kind, the search looks in titles, authors, kinds and tags, and Sort puts them in another order.
**Details** shows one mod with all its text.

**Download** puts a mod in a folder of its own in the mods folder, such as
`mods\boards\kaori-anette-board`. If the archive has a folder `mods`, its parts go to the same places in
ReTricky's. Otherwise its kind decides: Maps go in `maps`, Outfits in `skins`, Boards in
`boards`, Soundtracks in `music` and UI in `ui`, with camera presets in `ui\camera`
(docs/game/mods.md, "Where a download goes"). The folder that its uploader typed on TrickyHub is not used,
as it could be anything. Of an archive with a folder for each game, only the one called ReTricky is kept.
Afterwards the button opens the folder. Other kinds, such as tools, open their page instead. Camera
presets and title screens in a UI mod can be used at once (docs/game/mods.md). ReTricky does not load the
other mods before v2.0, but the Mods screen lists them.

**Sign in / Register** opens TrickyHub in the player's browser and shows a code. There the player signs in,
checks that the page shows the same code, and agrees. The launcher never sees a password. It gets a token,
kept in `user-data\trickyhub`, that can only show who the player is. From then on their name and picture are
in the button's place, with a menu: Upload a mod, My profile, My account, Review queue (only for those who may
approve mods) and Sign out. All but the last open TrickyHub in the browser, where the player signs in as usual.

The narrow panel is the Community Feed: videos and Shorts by creators on YouTube, and the pictures that
members share in TrickyHub's gallery. While there are none, the mods' own pictures stand in. A click opens them
in the player's browser, which is also where a picture can be liked.

**Creators** are in `launcher\community.txt` (its source is `launcher/ui/community.txt`, which says how it is
written): a name, the id of the YouTube channel, and a few videos to fall back on. To add one, add a part to
that file.

**Videos** are those with SSX, ReTricky or OpenTricky in their title, the newest first. They come from each
channel's two public feeds, one of all videos and one of the Shorts, which have the last 15 each and need no
account or key. The ones in the file come after them. Of a creator's videos with the same title, such as
streams, only the newest shows. Emoji and tags at the end of a title are left out.

**When it asks.** Nothing is asked before the player opens the screen for the first time after starting the
launcher. Then `launcher/community_feed.cpp` asks YouTube and TrickyHub in the background, with the system's
curl. The answers and pictures are kept in `user-data\community` and show at once the next time, also
without a network. The very first time without a network, the videos in the file show without pictures, and
a line says that TrickyHub could not be reached.

While it shows, the background is one without riders, from `launcher\backgrounds\community`
(`assets/backgrounds/community` in the repository). There is a blue and an orange one, and the
launcher takes the one nearest in colour to the background of the other screens, also when that is a
picture of the player's own. It starts below the top bar.

## The Mods screen

The Mods screen lists the player's mods, with a tab for each kind: Maps, Skins, Boards, Music and UI.
A mod shows its name, version, author and picture, as far as it has them. One that cannot be used, such
as one with a damaged file, says why.

A note on each tab says what the game does with these mods. **Map support and texture support come in
v2.0:** until then, maps, outfits, boards and UI packages can be added and switched on and off, but do
not show in the game. Music comes in a later version. Title screens and camera presets work now.

- A click on a mod switches it on or off. Every change is saved at once.
- **The UI tab** has the title screens in `mods/ui/title`, the camera presets in `mods/ui/camera`, those
  inside UI mods, and the other UI mods in `mods/ui`. Any number can be on, but only one title screen, which
  is the same choice as Title Screen Artwork on the settings screen. The camera presets that are on are
  the ones to choose from there, under Gameplay, Camera Presets. The one chosen is marked **In use**.
- **Title screens can take turns.** With two or more, the box switches one on, and a click on the rest
  of the row **highlights** it. Highlight those you want, in their order, and press **Set Mods in
  Rotation**. Then choose **In order 1 2 3** or **Random**. **Stop rotation** ends it. To add to a
  rotation or take from it, click another row: those in the rotation are highlighted with it.
- **Open Folder** opens the folder of the tab, and **Refresh** looks again what is in it. The launcher
  also does that when the player comes back to its window.

This screen only reads mods: it changes nothing in the mods folder, and links that lead out of it are not
followed. What is on is kept as docs/game/mods.md says.

## The settings screen

The settings screen has the tabs of the game's own settings menu, Display, Graphics,
Gameplay, Controls, Misc and Presets (docs/game/settings-menu.md says what is on each).
The disk is imported on Misc. The texture packs and title pictures to choose from on Graphics
are looked for when a tab is opened and when the player comes back to the window.

Number settings are sliders. Defaults on the Controls tab puts back the controls only; on
the other tabs it puts back everything else.

The Presets tab keeps up to three sets of all the settings, controls too, such as one
for each screen or controller. The game's own menu has the same presets.

- **Save** on a row keeps the settings as they are shown. If that would replace other
  settings, it asks "Replace?" and wants a second press.
- **Load** shows the preset's settings. Like any other change, they are saved by Save or
  Start Game.
- **Delete** empties the preset. It asks "Delete?" and wants a second press too.

When the game closes, the launcher reads the settings and presets again, as they may
have been saved in the game.

## Keys and controllers

The launcher works without a mouse:

| Keyboard | Controller | Does |
|----------|------------|------|
| Arrow keys | D-pad or left stick | Move between buttons and rows; left and right change a setting |
| Enter, Space | A, Start | Press the chosen button |
| Escape, Backspace | B, Y | Back to the home screen. On the Mods screen, first ends highlighting |
| Delete | X | On the Controls tab: leave the chosen control without a key or button |
| Page Up / Page Down, Tab | Left / right shoulder | Previous / next tab of the settings or the mods |

The top bar is the first line on every screen: go up to it, then left and right.

The first key or button only shows which button is chosen (with an amber
frame). Moving the mouse hides the frame again. This is in
`launcher/launcher_input.cpp`.

## Changing the controls

The Controls tab lists everything on the controller with the controller button
and the key for it. Click one, then press the new key or button within five
seconds; all four shoulder buttons, the sticks and extra paddles count. If
another control already used it, the two swap.

The × leaves a control without one. While a key is waited for, B on the
controller cancels; while a button is waited for, Escape does; a click somewhere
else ends both. Without a controller the launcher says so, and
`logs/launcher.log` names those it found.

F1, F2 and F10 cannot be used, as they always open the settings menu, take a
screenshot and switch soft shadows. The game's own settings menu has the same tab
(docs/game/settings-menu.md), and docs/game/settings.md says how the controls are
saved.

At the top of the first column, two arrows choose the controller profile: Xbox,
Xbox Alt, Xbox 360, PS2, GC, GC Alt or Switch. Each profile has a section of its
own for the buttons, which keeps the player's changes.

They all start with the same buttons and play the same, like the PS2 version: both
bumpers and both triggers grab, one button boosts, and Select goes back to the course
(docs/game/grabs.md). Only the names and the pictures differ. The buttons go by their
place, whatever letter is on them.

The names beside the pictures are those on the chosen controller: Cross, Circle,
Square and Triangle for the PS2 (`shownControls` in `settings/src/controls.cpp`). The
others are the same for all: Left Bumper, Right Bumper, Left Trigger, Right Trigger,
Start and Select.

The rows are in the order A, B, X, Y for every controller, so on a GameCube or Switch
controller the row "X" has what is at the place of that controller's X. A GameCube
controller has no left bumper and no Select, but those rows can be given another
button or a key.

The profile also decides which controller is shown: beside the controls, and in the game itself
(docs/graphics/controller-pictures.md).

The pictures come from the profile's folder in `icons` beside the launcher (`assets/icons` in the repository,
whose README lists the folders and file names), then from `icons\xbox`, and then from the player's own copy of
the game, which has the Xbox controller's (`input/src/button_icons.cpp`). So a profile without pictures of its
own shows the Xbox's.

The look: the dark top bar and, for the settings, a dark see-through panel on the left, over a
background picture, with white text and an amber Start Game button. Buttons use Bullet
SmallCaps; all other text, the top bar's too, uses Eurostile Extended Bold. That font is wide,
so the top bar's text shrinks when it would reach the logo (`launcher/top_bar.cpp`).

The bar, its chosen tab and its site buttons take their colour from the background picture on
show, also from pictures added later (`launcher/bar_colours.cpp`): the most common strong
colour in its left half, dark for the bar and bright for the tab.

The window opens 16:9, at most two thirds of the screen's height, and can be resized. The
screens are laid out in `launcher/ui/launcher.rml` and styled in `launcher/ui/launcher.rcss`,
so they can be changed without touching the code.

## Where things are

The launcher expects the dist folder's layout, as `build-game.bat` makes it:

```
retricky-launcher.exe   the launcher
retricky.exe            the game
launcher\               the launcher's screens, icons and backgrounds, the ReTricky logo, links.txt and whats-new.txt
game-data\              the files from your disc
mods\                   the player's own mods (docs/game/mods.md)
user-data\              saves, game.toml, the presets and the theme folder
licences\               licences of the libraries the launcher is built with
installer\              releases only: what builds the game's code from the disc
game-code.dll           releases only: that code, once it is built
```

## Importing the disk

Without game-data (the files from the disc), the Start Game button says Insert
Disk and leads to the Misc tab of the settings. There, "Import disc image..."
asks for the image of the player's own disc (.iso or .xiso).

It is checked to be the supported disc (SSX Tricky, Xbox, USA, by the SHA-256
of its default.xbe), then its files are copied into `game-data.importing` with
a progress bar, and that folder is renamed to `game-data` once every file is
in. This is the same check and copy as `rtinstall extract` (tools/iso).

In a release the launcher then builds the game's own code from the copied files
(`launcher/game_builder.cpp`; docs/building/releases.md says how and why).
Meanwhile the button says Installing and the Misc tab shows how far it is. If
something goes wrong, the tab says what, with a "Try again" button, and the
details are in `logs\install.log`.

Closing the launcher stops it; the next time the launcher opens, it carries on
by itself. It also starts by itself when an update needs the code built again.
A developer build has no `installer` folder and skips this, as its code is in
`retricky.exe`.

Once the game is installed the home screen shows Start Game, and the Misc tab
its settings.

### Without the window

`retricky-launcher --install --disc=<image>` does the same without a window, for programs that set
ReTricky up for the player. It writes how far it is as `progress 0.35 Compiling...` and ends with
code 0 once the game is installed. If the disc image is not the right one, it writes
`wrong-input game` and why. What is done already is not done again: after an update, `--install` alone
builds the game's code again if that is needed. RecompLauncher uses this (docs/building/releases.md).

## Updates

When the launcher opens it asks GitHub for ReTricky's latest release
(`launcher/updater.cpp`). If that is newer than itself and has a zip for this
system, a box at the bottom right says so, such as "ReTricky 1.1 is out. You have
1.0.", with an **Update** button. Nothing is downloaded before the player presses
it. Then the launcher, without asking anything else,

1. downloads the zip, showing how far it is,
2. checks its SHA-256 against the one GitHub lists for it, and unpacks it,
3. puts its files over ReTricky's own (`launcher/update_files.cpp`), the launcher
   last,
4. starts the new launcher and closes. The new one says "Updated to ReTricky 1.1."
   If settings were changed and not saved, it waits for the player to press
   **Restart** instead.

If the new version needs the game's code built again, the new launcher does that by
itself, from the disc files already copied (see "Importing the disk").

`game-data`, `user-data`, `mods` and `logs` are never touched, except for ReTricky's own
letters in `mods\ui\letters\ReTricky`.

If anything goes wrong, or the launcher is closed during the download, ReTricky is as it
was, and the box offers to try again. If files could not be replaced, `logs\update.log`
says why.

Replaced files are kept as `*.before-update` until the new launcher has started. Files
that a new version no longer has are not deleted.

While files are being replaced the game cannot be started and nothing can be imported;
while something is being imported, an update cannot start.

If GitHub answers and there is nothing newer, "Game is up to date." shows for a
while. Without a network or with no release, nothing shows, as nothing was checked.

With RecompLauncher (it sets `RECOMPLAUNCHER=1`), the launcher does not look for updates: that
program installs every release itself. What's New then shows `launcher\whats-new.txt`.

### Versions

A version is two numbers: the second one goes up for fixes (1.1, 1.2), the first
one for something big (2.0). A third is possible (1.1.1). Each counts on its own,
so 1.10 is newer than 1.9. The launcher always goes straight to the latest release.
How to publish one: docs/building/releases.md.

### Builds without it

Only builds with `RETRICKY_SELF_UPDATE` can update themselves. `pack-release.bat`
turns it on. Developer builds (`build-game.bat`) leave it off, as a release must not
replace them; `launcher/updater_none.cpp` stands in for it and never finds an update.

An unsigned program that downloads and replaces programs can look like malware to
antivirus programs. Windows Defender took a build with an earlier updater for a trojan
on 2026-12-24; whether the updater was the reason is not known.

## Notices

What just happened shows in a dark strip at the bottom right. Good news, such as
"Settings saved.", has a green tick and goes away after eight seconds. Anything
else stays until something replaces it.

## What's New

The box on the home screen shows the notes of ReTricky's latest release on GitHub: its
title, the day it was published, and its text. They come with the answer to the question
whether there is an update (see "Updates"), so a change to the notes on GitHub shows the
next time a launcher opens. When a newer version is out, the box shows what is new in it.

The notes are written in Markdown, and the box shows plain text
(`launcher/release_notes.cpp`). Headings, lists, numbered lists and paragraphs keep their
shape. Bold, code and links keep only their words, and pictures are left out.

GitHub's answer is kept in `user-data\latest-release.json`, so that the notes show at once
and also without a network.

Until there is such an answer, and in builds without `RETRICKY_SELF_UPDATE`, the box shows
`launcher\whats-new.txt` instead (its source is `launcher/ui/whats-new.txt`): a title, a
line under it such as a date, and points written for players, sorted under headings. The
file says how. Change it for each release.

"Full release notes on GitHub" opens the release's page, or the web page in the file's
`Notes` line, and is left out without one. Without a title, the box is left out.

Its frame and headings take their colours from the background, as the top bar does.

## Site buttons

The buttons at the top right (TrickyHub, OpenSlope, Discord, GitHub) come from
`launcher\links.txt`, one site per line:

```
Join Discord = https://discord.gg/TQJJsWuSwu | discord.png
```

With `| logo only` after the picture, the button shows just that, for a logo
that has the name in it; if the picture is missing, the name shows instead.

A click opens the address in the player's web browser. Only `https://`
addresses are used, and a line starting with `#` is hidden. While the repository
is private, only its members can open the GitHub page. The file can be edited
without a new build; its source is `launcher/ui/links.txt`.

## Icons

The icons are plain PNG pictures in `launcher/ui/icons` (`launcher\icons` in the dist
folder). The site buttons have the logos of their sites; the others were drawn for
ReTricky.

To change one, put another picture there under the same name, with a see-through
background, square (a word logo can be wide) and about 40 pixels high, as larger ones get
rough edges when they are shown this small, and run `build-game.bat`. A picture changed
only in the dist folder shows at once, but the next build replaces it.

| File | Where |
|------|-------|
| `trickyhub.png`, `openslope.png`, `discord.png`, `github.png` | The site buttons, in their own colours |
| `home.png`, `community.png`, `mods.png`, `settings.png` | The tabs. Draw them in white: the launcher colours them |
| `check.png` | A mod that is on |
| `done.png`, `note.png` | The notices |

## Pictures of the choices

Beside the settings, the launcher shows what a choice looks like in the game, for those it has
a picture of: point at a row or change it, and the picture on the right goes with the choice.

- **Race HUD Shape**, **Menus**, **Text**, **Sun Glare**, **Snow Look**, **Weather**,
  **Sharper Textures**, **Soft Shadows** and **Draw Distance** have a picture of every choice.
- **Shadow Softness** and **Render Quality** show the picture closest to the percentage.
- **Title Screen Artwork** shows the player's own picture, straight from `mods\ui\title` or a UI mod.

The pictures are in `assets/previews`, which the build copies to `launcher\previews`. Its
README says how to add one.

## The player's own art and quotes

Nothing from the game is shipped. The background is one of ReTricky's own pictures
in `launcher\backgrounds` (`assets/backgrounds` in the repository), a different one
each time the launcher opens. Without them the launcher draws an orange sky with
streaks and snowflakes. Players can use files of their own in `user-data\theme`,
which updates never touch:

| File | Used for |
|------|----------|
| `backgrounds\*.png` | Fill the window instead of ReTricky's backgrounds, taking turns in the same way (`user-data\launcher.toml` remembers which is next) |
| `background.png` | Joins the turns too |
| `characters.png` | Stands at the bottom right, three quarters of the window high |
| `quotes.txt` | One quote per line; one is picked at random each start and shown above Start Game, such as `"I got the skills to pay the bills!" ~Mac Fraser` |
| `display.ttf` (or `.otf`) | The font for titles and buttons, instead of Bullet SmallCaps |
| `body.ttf` (or `.otf`) | The font for all other text, instead of Eurostile Extended Bold |

Neither font is shipped, as both are sold fonts. Without them in the theme
folder, the launcher looks for them among the computer's installed fonts
(`launcher/launcher_fonts.cpp`), by file name or by the names inside the font
file.

A font is only used if it has ordinary letters and numbers. If Bullet
SmallCaps or Eurostile Extended Bold is not installed, the computer's own
fonts stand in: Arial on Windows and macOS, Liberation Sans or DejaVu Sans on
Linux.

The launcher's icon is the ReTricky snowflake, `assets/branding/retricky-icon.ico`
(the program in Explorer, through `launcher/retricky-launcher.rc`, which also
holds the name and version shown in the file's Properties) and
`retricky-icon.png` (the window, copied to the launcher folder). The game has a red one of its
own, `assets/branding/retricky-game-icon.ico`, through `game/retricky.rc`.

## How it is built

- `launcher/main.cpp`: the window, the loop and the command line
  (`--page settings`, `--page mods` or `--page community` opens on that screen, `--screenshot <file.bmp>`
  saves one frame and closes, for checking the look).
- `launcher/launcher_screens.cpp`: what the screens show and what their
  clicks do.
- `launcher/launcher_mods_screen.cpp`: the same for the Mods screen. `launcher/mod_finder.cpp` finds the
  mods, and `launcher/mod_list.cpp` has the list and what can be done with it.
- `launcher/community_screen.cpp`: the same for the Community screen, with
  `launcher/community_feed.cpp` (gets the answers and pictures),
  `launcher/mod_installer.cpp` (downloads mods), `launcher/hub_account.cpp` (signs in to TrickyHub),
  `launcher/community_content.cpp` (reads them) and `launcher/jpeg_picture.cpp` (YouTube's
  pictures are JPEGs, which SDL cannot read).
- `launcher/setting_previews.cpp`: which picture goes with which choice.
- `settings/src/setting_list.cpp`: each setting's name, note and choices. The
  settings menu in the game (docs/game/settings-menu.md) shows the same list.
- `launcher/game_starter.cpp`: starts the game and notices when it closes.
- `launcher/disk_importer.cpp`: checks and copies the disc image.
- `launcher/game_builder.cpp`: builds the game's code from it, in a release.
- `launcher/install_only.cpp`: does both without a window.
- `launcher/updater.cpp`: finds, downloads and installs updates, with
  `launcher/release_info.cpp` (versions and GitHub's answer),
  `launcher/release_notes.cpp` (its notes) and
  `launcher/update_files.cpp` (putting the files in place; on a Mac
  `update_files_mac.cpp`, which replaces the whole app);
  `launcher/updater_none.cpp` stands in for it in builds without updates.
- `launcher/launcher_input.cpp`: keys and controllers.
- `launcher/top_bar.cpp`: makes the top bar's text fit beside the logo.
- `launcher/site_links.cpp`: reads `links.txt`.
- `input/`: names of keys and controller buttons, and waiting for the player
  to press one; shared with the game. The texts shown for them come from
  `inputLabel` in `input/src/input_names.cpp`, and the button pictures from
  `input/src/button_icons.cpp`; neither touches what is saved.
- `launcher/launcher_art.cpp`, `launcher/launcher_fonts.cpp`: the background
  and the fonts.
- `launcher/rml_sdl_renderer.cpp`, `launcher/rml_sdl_system.cpp`: connect
  RmlUi to SDL's 2D renderer, the clock and the mouse.

RmlUi and FreeType are downloaded and built with it (`cmake/RmlUi.cmake`).

Portions of this software are copyright © 2024 The FreeType Project
(www.freetype.org). All rights reserved.

## Not done yet

Still to come: an Audio tab.
