# The mods folder

`mods` is beside `retricky.exe`, and the launcher makes it when it opens:

| Folder | For | Read by ReTricky |
|---|---|---|
| `mods\ui\title` | A title screen of your own, such as `titlescreen.png` (docs/graphics/title-screen-picture.md) | Yes |
| `mods\ui\letters\ReTricky` | ReTricky's own letters for the menus and the race HUD (assets/letters/README.md) | Yes |
| `mods\texturepacks` | HD texture packs, each in a folder of its own (docs/graphics/hd-textures.md) | Yes |
| `mods\maps` | Custom maps, each in a folder of its own (docs/game/custom-maps.md) | Yes |
| `mods\skins` | Outfits for the riders, each in a folder of its own (docs/game/custom-textures.md) | Yes |
| `mods\boards` | Boards, the same | Yes |
| `mods\packs` | Packages with several outfits and boards, the same | Yes |
| `mods\ui` | Pictures for the menus and the race HUD, the same | Yes |
| `mods\music` | Music | Later |

The names are in small letters, which matters on Linux. On Windows either works.

ReTricky's letters are the only files here that come with it, and an update replaces them. To
show others, leave these as they are and put yours in `user-data\pictures\letters`
(docs/graphics/own-pictures.md).

Updates never change anything else in this folder (`launcher/update_files.cpp`), and nothing
else in it is ever committed or packed. `launcher/mod_folders.cpp` makes the folders and their README. The game looks for the
folder beside its user-data folder.
