# Making a release

A release is one zip. A player unpacks it, starts `retricky-launcher.exe`, picks the
image of their own SSX Tricky disc, and plays. They need no developer tools.

```
pack-release.bat
```

makes `build\release\ReTricky-<version>-windows-x64.zip` and the same folder unpacked
beside it. The version is the one at the top of `CMakeLists.txt`. Only Windows is packed
so far.

## Why the game is finished on the player's PC

The game's own code has to be translated from the disc, and nothing from the disc may be
shared (docs/decisions.md, D-002). So the game is in two parts:

| Part | Made where | May be shared |
|---|---|---|
| `retricky.exe`: ReTricky's own code | Here, with `RETRICKY_BUILD_RELEASE_GAME` | Yes |
| `game-code.dll`: the translated code | On the player's PC, from their disc | **Never** |

`retricky.exe` loads the library when it starts (`game/main/game_code_loader.cpp`). The two
only know each other through the tables in `game/library/game_code_interface.h`.

`build-game.bat` still makes the developer build, with both parts in one program
(`RETRICKY_BUILD_GAME`). That one, and the `dist` folder, must not be shared.

## What happens on the player's PC

1. The launcher checks the disc image and copies its files to `game-data`.
2. The launcher runs `installer\tools\lifter\build_game_code.py` with the Python in
   `installer\python` (`launcher/game_builder.cpp`). The script translates `default.xbe`
   to C (`tools/lifter/lift.py`), compiles it with the compiler in `installer\compiler`
   and puts `game-code.dll` beside `retricky.exe`. It prints its progress for the launcher;
   everything it says is in `logs\install.log`.

This is done once. `game-code-version.txt` holds a hash of the scripts and headers that
decide what the library is. When an update changes one of them, the launcher builds the
library again by itself, from the files already copied.

It needs about 4 GB of free space, and 700 MB of free memory for each file compiled at the
same time (with less memory it compiles fewer at once).

## What is in the zip

`tools/release/pack_release.py` packs it. The compiler, Python and the disassembler are
official downloads, pinned by address and SHA-256 at the top of that script and kept in
`build\release-downloads`; only the parts the installer uses go in. Their licences are in
the `licences` folder. THIRD_PARTY.md lists them.

Before it writes the zip, the script stops if

- a file has a type used on the game disc, or is a `game-code` library,
- a file is the same as one in your `game-data` folder,
- a piece of the game's program is inside one of our programs,
- the programs were not built for a release, or not from the same sources as the scripts.

Controller pictures that Git ignores, as they come from a game disc, are left out.

A title picture in `assets\title\title-screen.png` is packed. The script cannot see what is
drawn on it, so check that yourself (docs/graphics/title-screen-picture.md).

The three sheets of letters in `assets\letters` are packed in `pictures\letters`.

## Before publishing

- Install it from the zip on a PC without Visual Studio, and play a race.
- The programs are not signed (D-009), so Windows SmartScreen asks before the first start.
- The launcher cannot update itself in this build. That needs `RETRICKY_SELF_UPDATE`, which
  made Windows Defender suspicious (docs/launcher.md, "Updates").

## Looking into a failed install

Run the script by hand from the folder of the launcher. `--keep-work` keeps the translated
code and the compiler's messages in `game-code.building`:

```
installer\python\python.exe installer\tools\lifter\build_game_code.py build --xbe game-data\default.xbe --output . --work game-code.building --lifter-dir installer\lifter --compiler installer\compiler\bin\clang.exe --keep-work
```

On Linux the same script works with the system's Python (with capstone 5.0.9) and C
compiler, and makes `game-code.so`.
