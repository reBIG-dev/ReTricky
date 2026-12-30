# The mods folder

`mods` is beside `retricky.exe`, and the launcher makes it when it opens:

| Folder | For | Read by ReTricky |
|---|---|---|
| `mods\ui\title` | A title screen of your own, such as `titlescreen.png` (docs/graphics/title-screen-picture.md) | Yes |
| `mods\ui\camera` | Camera presets: other cameras for races (docs/game/camera-presets.md) | Yes |
| `mods\ui\camera\ReTricky` | The camera presets that come with ReTricky | Yes |
| `mods\ui\letters\ReTricky` | ReTricky's own letters for the menus and the race HUD (assets/letters/README.md) | Yes |
| `mods\texturepacks` | HD texture packs, each in a folder of its own (docs/graphics/hd-textures.md) | Yes |
| `mods\maps` | Maps | Later |
| `mods\skins` | Outfits for the riders | Later |
| `mods\boards` | Boards | Later |
| `mods\music` | Music | Later |

The names are in small letters, which matters on Linux. On Windows either works.

ReTricky's letters and camera presets are the only files here that come with it. The launcher writes
the presets again each time it opens (`launcher/mod_folders.cpp`), and an update replaces the letters. To
show other letters, leave these as they are and put yours in `user-data\pictures\letters`
(docs/graphics/own-pictures.md).

Updates never change anything else in this folder (`launcher/update_files.cpp`), and nothing
else in it is ever committed or packed. `launcher/mod_folders.cpp` makes the folders and their README. The game looks for the
folder beside its user-data folder.
