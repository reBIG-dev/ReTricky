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

## Which mods are on

The launcher's **Mods** screen (docs/launcher.md) lists the maps, skins, boards, packs and UI mods,
switches each on or off, and sets mods **in rotation**, so that another one takes its turn each time
the game starts.

- A map, skin, board or pack that is **off** is not offered in the game. New ones are on.
- Only one **UI** mod can be on. Until you choose, it is the first in the list. A pack can have
  pictures for the menus too; the UI mod's come before those.
- A **rotation** goes by its numbers (1, 2, 3, and then 1 again) or at random, which never picks the
  same one twice running. It is set for each kind of mod on its own.

| In rotation | What happens each time the game starts |
|---|---|
| UI | The next one is on |
| Maps | The next one is in the list on Select Venue, and the others in the rotation are not |
| Skins, boards, packs | The riders wear the next one. This goes by outfit and by board: those made for the same one take turns on it. You can still pick another in the game |

The choices are in `user-data/mods.json`, by the names of the mods' folders. The launcher writes it, and
the game reads it when it starts and notes there whose turn it was. For outfits and boards that is in
`custom_texture_choices.json`, with what is picked in the game. Without `mods.json`, everything is on
that can be. The code is in `modding/src/mod_choices.cpp`.

## What is left alone

Updates never change anything else in this folder (`launcher/update_files.cpp`), and nothing
else in it is ever committed or packed. `launcher/mod_folders.cpp` makes the folders and their README.
The game looks for the folder beside its user-data folder.
