# The mods folder

`mods` is beside `retricky.exe`, and the launcher makes it when it opens:

| Folder | For | Read by ReTricky |
|---|---|---|
| `mods\ui\title` | A title screen of your own, such as `titlescreen.png` (docs/graphics/title-screen-picture.md) | Yes |
| `mods\ui\camera` | Camera presets: other cameras for races (docs/game/camera-presets.md) | Yes |
| `mods\ui\letters\ReTricky` | ReTricky's own letters for the menus and the race HUD (assets/letters/README.md) | Yes |
| `mods\texturepacks` | HD texture packs, each in a folder of its own (docs/graphics/hd-textures.md) | Yes |
| `mods\ui` | Other packages for the menus and the race HUD, each in a folder of its own | From v2.0 |
| `mods\maps` | Maps | From v2.0 |
| `mods\skins` | Outfits for the riders | From v2.0 |
| `mods\boards` | Boards | From v2.0 |
| `mods\music` | Music | Later |

The names are in small letters, which matters on Linux. On Windows either works.

ReTricky's letters are the only files here that come with it, and an update replaces them. To
show others, leave these as they are and put yours in `user-data\pictures\letters`
(docs/graphics/own-pictures.md).

## Which mods are on

The launcher's **Mods** screen (docs/launcher.md) lists the mods and switches them on and off.

**Title screens and camera presets** work now. One of each can be on, and that is a setting:
`display.title_artwork` and `game.camera_preset` in `user-data/game.toml` (docs/game/settings.md).

**Title screens can take turns:** another one each time the game starts, by their numbers (1, 2, 3, and
then 1 again) or at random, which never picks the same one twice running. `display.title_artwork` is
then `"rotation"`. Choosing anything else for it, in the launcher or with F1 in the game, ends the
rotation.

**Map support and texture support come in v2.0.** Until then the game does not read maps, outfits,
boards and UI packages. They can be switched on and off already, for when it does. Every mod is on until
the player switches it off, and of the UI packages only one can be on.

Which mods are on, and which title screens take turns, is in `user-data/mods.json`. The launcher
writes it, and the game notes there whose turn it was. The code is in `modding/src/mod_choices.cpp`.

## What makes a mod

The Mods screen looks for this in each mod's folder:

| Kind | Needs | Name, author, version |
|---|---|---|
| Maps | `custom.big`, from the map converter | `Slopesmith.json`, if there is one |
| Skins, boards, UI | `texture.json`, with the pictures it is for | `texture.json` |
| Music | Any file | The folder's name |

A `preview.png` in the folder is shown beside the name, or the picture that the JSON file gives as its
`preview`.

## What is left alone

Updates never change anything else in this folder (`launcher/update_files.cpp`), and nothing
else in it is ever committed or packed. `launcher/mod_folders.cpp` makes the folders and their README. The game looks for the
folder beside its user-data folder.
