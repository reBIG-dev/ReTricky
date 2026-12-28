# Custom textures

ReTricky can replace the game's textures with your own: rider **outfits**, **boards**, and pictures
in the **menus**, the race HUD and the loading screens. Nothing on the disc is changed: the pictures
are swapped as they are drawn.

The **texture tool** that makes the packages is in
[ReTricky Tools](https://github.com/SlawSimulation/ReTricky-Tools/tree/main/Custom-Texture-Tool). It
opens the textures of your own disc, exports them to edit, imports your pictures and saves the
package. The same packages work in OpenTricky and in ReTricky.

## In the game

- On the **outfit** screen, a fourth prompt reads **outfit mods** with **R3**: the right stick,
  pressed. On the keyboard that is **M**, unless changed under Controls. The prompt is only there
  when you have an outfit for that rider.
- **R3** opens a list with **Original** and every package made for the outfit in view. **Up** and
  **down** move, and each one is shown on the rider straight away. **Select** keeps it, and
  **previous** or **R3** puts back what was there before.
- The **board** screen has the same, with **board mods**.
- Once picked, the package's name for that outfit or board is shown in place of the game's own.
- Each outfit and board of a **pack** is offered on its own screen, under its own name.
- Packages for the **menus** need no choosing in the game. One is on at a time: which one is chosen on
  the launcher's Mods screen.
- The Mods screen can also switch outfits and boards off, or have them take turns
  ([the mods folder](mods.md#which-mods-are-on)).

What you pick is kept in `custom_texture_choices.json`, beside the game's saves. New packages are
found when the game starts. The log lists them, and says why one is left out.

A custom texture comes before an [HD texture pack](../graphics/hd-textures.md) and before ReTricky's
own letters. The one exception is the picture of the controller's buttons, unless the buttons shown
are the Xbox's own.

## Texture packages

Each package has a folder of its own in [the mods folder](mods.md): in `mods\skins`, `mods\boards`,
`mods\ui` or `mods\packs`.

```
mods\
    boards\
        ALL Element boards for Brodi\
            texture.json        what the package is and what it replaces
            brodi1_bord.xsh     the game's texture bank with the new pictures
            brodi2_bord.xsh     (one for each of the game's files that the package changes)
```

The `.xsh` files are texture banks such as the game's own, with pictures in DXT1, DXT3, DXT5 or 32
bits a pixel, of up to 8192 x 8192. Only the pictures that `texture.json` lists are used.

| In `texture.json` | Meaning |
|---|---|
| `title`, `description`, `author`, `version` | Shown in the list |
| `items` | One for each outfit, each board, or the pictures for the menus |
| `type` of an item | `skin`, `board` or `ui` |
| `rider` | The rider's name as the game's files spell it, such as `brodi` |
| `outfit` or `board` | Which one it is for: 1 to 7, or 1 to 12. Outfit 0 is the rider's head or helmet, which goes with every outfit |
| `name` | The name shown for it. If empty, the package's title |
| `files` | The banks: the name of each `file`, and its `textures` |
| `index` | A picture's place in the bank, from 0 |
| `gameWidth`, `gameHeight` | The size of the game's picture |
| `keys` | What the game's picture is recognised by (see below) |

The tool's first packages hold one outfit or board, with all of this at the outside instead of under
`items`. Those work too.

## How it works

The code is in `game/main`:

| File | What it does |
|---|---|
| `custom_textures.cpp` | The outfit and board screens: the prompt, the list, and the name of what is picked |
| `custom_texture_packages.cpp` (in `modding/src`) | Finds the packages and reads `texture.json` |
| `custom_texture_choices.cpp` | Reads and writes what the player has picked |
| `custom_texture_pictures.cpp` | Finds the picture in place of one of the game's |
| `texture_bank.cpp` | Reads the pictures in an `.xsh` file |

The prompt, the list and the screens' lines of text are shared with
[custom maps](custom-maps.md#how-it-works).

**Recognising a picture.** A key is the FNV-1a hash, 64 bits, of the game's picture in its full size,
8 bytes at a time (`content_hash.h`). `replaced_direct3d.cpp` works it out for each texture that the
game draws with, and asks whether a package in use has a picture for it. The game stores some 32-bit
pictures in another order than its files do, so those have two keys. Without any packages, nothing is
looked up.

**Reading.** A picture is read when the game first draws with it, on another thread. Its smaller sizes
are made from it. Each of a pixel's four numbers is averaged on its own, as the fourth can be how
much an outfit shines.

**Which one wins.** Everything picked is in use at the same time, for all riders. If two packages
replace the same picture, such as two outfits that each bring a head for the same rider, the one that
was put in use last is shown.
