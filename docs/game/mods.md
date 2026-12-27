# The mods folder

`mods` is beside `retricky.exe`, and the launcher makes it when it opens:

| Folder | For | Read by ReTricky |
|---|---|---|
| `mods\ui\title` | A title screen of your own, such as `titlescreen.png` (docs/graphics/title-screen-picture.md) | Yes |
| `mods\texturepacks` | HD texture packs, each in a folder of its own (docs/graphics/hd-textures.md) | Yes |
| `mods\maps` | Maps | Later |
| `mods\skins` | Outfits for the riders | Later |
| `mods\boards` | Boards | Later |
| `mods\music` | Music | Later |

The names are in small letters, which matters on Linux. On Windows either works.

Updates never change this folder (`launcher/update_files.cpp`), and it is never committed or
packed. `launcher/mod_folders.cpp` makes the folders and their README. The game looks for the
folder beside its user-data folder.
