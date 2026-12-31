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

**Title screens and camera presets** work now.

**Any number of camera presets can be on**, and a new one is on. Those are the ones to choose from under
Camera Presets, in the launcher's settings and with F1. One of them is in use at a time, or the game's own
cameras: `game.camera_preset` in `user-data/game.toml` (docs/game/settings.md). The Mods screen marks it
**In use**. If it is switched off, the game's own cameras are used again.

**One title screen can be on**, which is also a setting: `display.title_artwork`.

**Title screens can take turns:** another one each time the game starts, by their numbers (1, 2, 3, and
then 1 again) or at random, which never picks the same one twice running. `display.title_artwork` is
then `"rotation"`. Choosing anything else for it, in the launcher or with F1 in the game, ends the
rotation.

**Map support and texture support come in v2.0.** Until then the game does not read maps, outfits,
boards and UI packages. They can be switched on and off already, for when it does. Every mod is on until
the player switches it off.

Which mods are on, and which title screens take turns, is in `user-data/mods.json`. The launcher
writes it, and the game notes there whose turn it was. The code is in `modding/src/mod_choices.cpp`.

## Camera presets and title screens in a UI mod

Those from the Community page get a folder of their own in `mods\ui\camera` or `mods\ui\title`, such as
`mods\ui\camera\my-cameras` (see "Where a download goes"). They are used from there, and so are those in a
folder that the player put there: no file has to be moved. They are in the settings, in F1 and on the Mods
screen's UI tab, beside the files straight in `mods\ui\camera` and `mods\ui\title`.

They are also found in the other mods in `mods\ui`: straight in the mod's folder, in a folder `camera` or
`title` in it, or in `mods\ui\camera` and `mods\ui\title` in it. What counts as what:

- **A camera preset** is a file that ends in `.toml`, in one of those places.
- **A title screen** is a PNG picture in a folder `title`. If the mod has no folders and no camera
  presets, PNG pictures straight in it count too.
- **Never a title screen** are: any picture in a mod in `mods\ui` with a `texture.json`, as those are for
  the menus and the race HUD; `preview.png`, which shows the mod; pictures named like those of HD texture packs; and
  pictures beside a camera preset or in any other folder.

The settings name such a file by its place in `mods\ui`, such as `camera/my-cameras/mine.toml`, so two mods can
have files with the same name. If two presets are called the same, the settings show the second with a 2
behind its name, and the Mods screen says where each is.

Each of them has its own switch on the Mods screen. If the camera preset in use is deleted, the game has SSX
Tricky's cameras. A mod with nothing else in it is not
listed again under "Other UI mods". The code is in `modding/src/ui_mods.cpp`.

**A preset's picture** on the Mods screen is the one that the `texture.json` in its folder gives as its
`preview`, or else `preview.png`. If that file has a `version`, it is shown too. A preset that lies
straight in `mods\ui\camera` has no picture. Name and author are always those in the preset itself.

## Where a download goes

People pack their mods in many ways. The folder that holds a mod's own files, such as the preset, its
`preview.png` and its `texture.json`, goes where ReTricky looks for its kind:

| In the archive | In ReTricky's folder |
|---|---|
| `mods\ui\camera\my-cameras\`, also in other folders | `mods\ui\camera\my-cameras\` |
| `camera\my-cameras\` or `ui\camera\my-cameras\` | `mods\ui\camera\my-cameras\` |
| Only a preset `mine.toml`, with or without a folder around it | `mods\ui\camera\mine\` |
| `mods\ui\title\snow.png` | `mods\ui\title\<mod>\snow.png` |
| `mods\boards\one\` and `mods\skins\two\` | The same two |
| A texture package or a map | `mods\<kind>\<mod>\` |

`<mod>` is the mod's id on TrickyHub, and it is also the name wherever the archive has none. Small and capital
letters make no difference. A `preview.png`, `texture.json` or readme on the way to the mod goes along with it.
Whatever fits none of this stays together, in `mods\<kind>\<mod>`.

Nothing that is there already is ever replaced: if a name is taken, the new mod gets another one. Where each
mod went is in `user-data\community-mods.txt`, so the Community page knows which ones are there. To remove a
mod, delete its folder.

Test versions of 1.1 put some camera presets too deep, such as in `mods\ui\my-mod\camera\my-cameras`. When it
opens, the launcher moves those to `mods\ui\camera\my-cameras`, if that name is free. One that was
chosen stays chosen. The code is in `launcher/mod_places.cpp`.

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
