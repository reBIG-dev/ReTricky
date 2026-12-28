# Making a release

A release is one zip. A player unpacks it, starts `retricky-launcher.exe`, picks the
image of their own SSX Tricky disc, and plays. They need no developer tools.

```
pack-release.bat
```

makes `build\release\ReTricky-<version>-windows-x64.zip` and the same folder unpacked
beside it. The version is the one at the top of `CMakeLists.txt`.

The Linux zip is packed on GitHub: open **Actions**, choose **Linux release** and press
**Run workflow**. When the run is done, `ReTricky-linux` is at the bottom of its page. That
download holds the zip to publish, `ReTricky-<version>-linux-x64.zip`.

On a Linux PC, `./pack-release.sh` makes the same zip in `build/release`. It needs GCC 12,
CMake 3.24, Ninja, Python and the packages listed in `.github/workflows/linux-release.yml`.
Programs only start on a Linux as new as the one they were built on, or newer, so build
what you publish on Ubuntu 22.04, as the workflow does.

The Mac zip is packed on GitHub too, with **Mac release**. It is
`ReTricky-<version>-macos.zip`, for Apple silicon and Intel. On a Mac, `./pack-release-mac.sh`
makes it; that needs Xcode's command line tools, CMake 3.24 and Ninja. GitHub counts each
minute on its Macs as ten.

The repository can be in any folder. A release build leaves the path of that folder out of
the programs (`cmake/HideBuildFolder.cmake`), so there is no need to build in a folder
elsewhere. The programs of `build-game.bat` do hold it, which is one more reason not to
share them.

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

On Linux the library is `game-code.so`, and the script runs with the system's own Python
(3.10 or newer).

On a Mac it is `game-code.dylib`. It goes with the player's other files into
`~/Library/Application Support/ReTricky`, because nothing may be written into an app.

It needs about 4 GB of free space. How many files it compiles at once depends on the free
memory: 700 MB for each on Windows. On Linux and Macs it is 1200 MB for each, and 1.5 GB is
left free, because the compiler there needs more. macOS does not say how much memory is free,
so half of all of it is counted.

## What is in the zip

`tools/release/pack_release.py` packs it. The compiler, Python and the disassembler are
official downloads, pinned by address and SHA-256 at the top of that script and kept in
`build\release-downloads`; only the parts the installer uses go in. Their licences are in
the `licences` folder. THIRD_PARTY.md lists them.

| | Windows | Linux | Mac |
|---|---|---|---|
| Compiler | Clang from llvm-mingw | Zig, started as a C compiler by `installer/compiler/bin/clang` | As on Linux |
| Python | In the zip | The system's own | In the zip |
| Disassembler | In `installer\python` | In `installer/lifter`, beside the tools that use it | As on Linux |

The Mac zip holds one app, `ReTricky.app`. `tools/release/mac_app.py` makes it and shows what
is where inside. Everything named here is in its `Contents/Resources`.

Before it writes the zip, the script stops if

- a file has a type used on the game disc, or is a `game-code` library,
- a picture is one of those that were removed because they are not ReTricky's own
  (`tools/ci/check_no_game_data.py`),
- a file is the same as one in your `game-data` folder,
- a piece of the game's program is inside one of our programs,
- the programs were not built for a release, or not from the same sources as the scripts,
- one of our programs holds the path of the folder it was built in, or of your user folder.

Controller pictures that Git ignores, as they come from a game disc, are left out.

The three sheets of letters in `assets\letters` are packed in `mods\ui\letters\ReTricky`.

## RecompLauncher

[RecompLauncher](https://recomplauncher.com) installs games like ReTricky from their releases. It reads
`recomplauncher.json` at the top of the zip, beside the launcher or the Mac app. Without that file it cannot set
ReTricky up.

The file is in the top folder of the repository, and `pack_release.py` puts it in every zip. It is the
same for every system: RecompLauncher takes the program made for the player's system. Packing
stops if the file is missing or wrong (`tools/ci/check_recomplauncher_file.py`, which GitHub runs for
every change too). It says

- which disc image to ask the player for,
- how to install the game from it: `retricky-launcher --install` (docs/launcher.md, "Without the
  window"),
- that Play opens ReTricky's launcher,
- where saves, settings, presets, logs and mods are.

After changing it, check it against the [schema](https://recomplauncher.com/schema/recomplauncher.json)
and read the [guide](https://recomplauncher.com/sdk-files/guide.md). Keep the places under `saves` in
their order: RecompLauncher matches a player's older copies by it. `user-data/trickyhub` must
never be one of them, because it holds the player's sign-in.

On a Mac the player's files are then beside `ReTricky.app` and not in Application Support, so that
the places in the file are right there too.

RecompLauncher unpacks a new version over the old one and leaves the files that were not in the old
zip, so nothing of the player's may ever be in a zip.

## Before publishing

- Install it from the zip on a PC without Visual Studio, and play a race.
- The programs are not signed (D-009), so Windows SmartScreen asks before the first start.
  On a Mac the player has to allow the app in System Settings.
- Check the packed `retricky-launcher.exe` with Windows Defender: it can download and
  replace programs, which antivirus programs may take for malware (docs/launcher.md,
  "Updates").

## Publishing

Players' launchers find a release by themselves once it is on GitHub.

1. Set the version at the top of `CMakeLists.txt`, such as `1.1`, and update
   `launcher/ui/whats-new.txt`.
2. Run `pack-release.bat`.
3. On GitHub, make a release with the tag `v` and that same version, such as `v1.1`, and
   attach the zip without changing its name. Do not mark it as a pre-release.
   The title and text you write there are what players see under What's New in the launcher.
   The Linux zip goes with the same release. It can be added later too: until then,
   launchers on Linux offer no update. The same goes for the Mac zip.

The tag and the version in `CMakeLists.txt` must be the same. With an older version in
the programs, the launcher would offer the same update again and again.

The repository must be public: GitHub tells others nothing about a private one.

## Trying an update out

To see an update happen without publishing anything, configure a build with
`-DRETRICKY_LATEST_RELEASE_ADDRESS=http://localhost:8000/latest.json` and serve that
file and a zip of a newer version from a folder with `python -m http.server`. The file
needs what GitHub's answer has:

```
{"html_url": "http://localhost:8000", "tag_name": "v9.0", "name": "ReTricky 9.0", "assets": [{"name": "ReTricky-9.0-windows-x64.zip",
 "size": 123, "digest": "sha256:...",
 "browser_download_url": "http://localhost:8000/ReTricky-9.0-windows-x64.zip"}],
 "published_at": "2030-01-01T12:00:00Z", "body": "## New\n- A point"}
```

Never publish such a build. The address stays in the build folder until it is
configured again, so use a build folder of its own.

## Looking into a failed install

Run the script by hand from the folder of the launcher. `--keep-work` keeps the translated
code and the compiler's messages in `game-code.building`:

```
installer\python\python.exe installer\tools\lifter\build_game_code.py build --xbe game-data\default.xbe --output . --work game-code.building --lifter-dir installer\lifter --compiler installer\compiler\bin\clang.exe --keep-work
```

On Linux:

```
python3 installer/tools/lifter/build_game_code.py build --xbe game-data/default.xbe --output . --work game-code.building --lifter-dir installer/lifter --compiler installer/compiler/bin/clang --keep-work
```
