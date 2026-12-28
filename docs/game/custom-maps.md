# Custom maps

ReTricky can race maps made in [Slopesmith](https://github.com/swax/OpenSlope), the SSX Tricky map
editor. A map is converted once and put in `mods\maps`. The game does not have to be built again.

The **map converter** is in
[ReTricky Tools](https://github.com/SlawSimulation/ReTricky-Tools/tree/main/Custom-Maps-Converter),
with a step-by-step guide. The same packages work in OpenTricky and in ReTricky.

## In the game

- On **Select Venue**, a fourth prompt reads **custom maps** with **R3**: the right stick, pressed.
  On the keyboard that is **M**, unless changed under Controls. Without any maps, the prompt is not
  there.
- **R3** opens the list of your maps. **Up** and **down** move, **select** picks a map, and
  **previous** or **R3** closes the list.
- The map takes the place of the venue you are on, with the venue's sky, sounds and music. Its title,
  description, author and picture are shown, and **select** races it. Moving to another venue puts
  everything back.
- Maps can be raced in **Single Event** (race, showoff and time challenge) and in **Practice**. They
  are not offered in **World Circuit** or the trick tutorial.

Maps can be switched off, and can take turns, on the launcher's Mods screen
([the mods folder](mods.md#which-mods-are-on)). New maps are found when the game starts. The log lists them, and says why one is left out.

## Map packages

Each map has a folder of its own in `mods\maps` ([the mods folder](mods.md)):

```
mods\
    maps\
        SLAW-TRACKED\
            custom.big          the course, in the game's own format
            Slopesmith.json     its title, author, description and version
            preview.png         the picture on the venue's screen (optional)
```

| In `Slopesmith.json` | Shown as |
|---|---|
| `title` | The map's name, in the list and on the venue |
| `description` | The text under the venue |
| `author` | "Author: ..." after the description |
| `version` | "Version ..." after the author |

A map without a picture shows a card that reads "CUSTOM MAP, no preview".

## Records

The best times and scores on custom maps are kept in `custom_map_records.json`, beside the game's
saves. There is one entry for each map, by the name of its folder, so renaming the folder starts its
records anew.

The results of a race on a map show that map's records. The venue's own are put back before the game
saves, so a save never holds times from a custom map.

## How it works

The code is in `game/main`:

| File | What it does |
|---|---|
| `custom_maps.cpp` | Select Venue: the prompt, the map picked, its texts and picture, and its records |
| `custom_map_packages.cpp` (in `modding/src`) | Finds the maps and reads their files |
| `custom_map_records.cpp` | Reads and writes the records |
| `r3_menu.cpp`, `menu_list.cpp` | The prompt and the list, shared with [custom textures](custom-textures.md) |
| `game_menus.cpp` | Reads and changes the game's menus, shared too |
| `wrapped_functions.cpp` | Called in place of the game's functions listed below |

**The game's functions.** `tools/lifter/lift.py` lists the functions that ReTricky has to run
something before or after (`WRAPPED_FUNCTIONS`). The translated code calls ReTricky in their place,
which then runs the game's own. Without any maps, it only does the latter.

**The course.** The game asks for a venue's archive, such as `data\models\gari.big`, and looks for
files in it by the venue's own name. ReTricky writes a copy of `custom.big` with its files renamed for
that venue to `user-data\custom-map\course.big`, and the game reads that instead, until the player is
back at Select Venue.

**The pictures.** The venue's screen shows a video. While a map is picked, ReTricky draws its picture
wherever the game draws the texture of that video. The prompt has the shape of the left stick, which
the game has a picture of, and is drawn with `assets/icons/custom_maps/r3.png`.

**Props.** In a map, an effect can make a prop fall that has no weight or size. The game does not
check that and would crash, so ReTricky leaves such a prop where it is.

**The finish.** The results come once the players' riders have come to rest. If a map has no ground
behind its finish line, a rider falls for ever there, so ReTricky ends the wait after four seconds in
the air.
