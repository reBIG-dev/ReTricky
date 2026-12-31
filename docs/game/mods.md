# The mods folder

`mods` is beside `retricky.exe`, and the launcher makes it when it opens:

| Folder | For | Read by ReTricky |
|---|---|---|
| `mods\ui\title` | A title screen of your own, such as `titlescreen.png` (docs/graphics/title-screen-picture.md) | Yes |
| `mods\ui\camera` | Camera presets: other cameras for races (docs/game/camera-presets.md) | Yes |
| `mods\ui\letters\ReTricky` | ReTricky's own letters for the menus and the race HUD (assets/letters/README.md) | Yes |
| `mods\texturepacks` | HD texture packs, each in a folder of its own (docs/graphics/hd-textures.md) | Yes |
| `mods\ui` | UI mods, each in a folder of its own | Camera presets and title screens in them: yes. Other pictures for the menus and the race HUD: from v2.0 |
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

## Camera presets and title screens in a UI mod

A UI mod from the Community page gets a folder of its own, `mods\ui\<mod>`. The camera presets and title
screens in it are used from there: no file has to be moved. They are in the settings, in F1 and on the Mods
screen's UI tab, beside those in `mods\ui\camera` and `mods\ui\title`. This works the same for a mod that
the player unpacked there.

It does not matter how the zip was made. The files can be straight in it, in a folder `camera` or
`title`, or in `mods\ui\camera` and `mods\ui\title`, each also with a folder `ReTricky` or another one around
it, and with a readme beside it. What counts as what:

- **A camera preset** is a file that ends in `.toml`, in one of those places.
- **A title screen** is a PNG picture in a folder `title`. If the mod has no folders and no camera
  presets, PNG pictures straight in it count too.
- **Never a title screen** are: any picture in a mod with a `texture.json`, as those are for the menus
  and the race HUD; `preview.png`, which shows the mod; pictures named like those of HD texture packs; and
  pictures beside a camera preset or in any other folder.

The settings name such a file by its place in `mods\ui`, such as `my-mod/camera/mine.toml`, so two mods can
have files with the same name. If two presets are called the same, the settings show the second with a 2
behind its name, and the Mods screen says where each is.

Each of them has its own switch on the Mods screen. A camera preset is off until it is chosen. Switched off, a preset
leaves SSX Tricky's cameras, and so does one that is deleted. A mod with nothing else in it is not
listed again under "Other UI mods". The code is in `modding/src/ui_mods.cpp`.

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
