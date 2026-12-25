# Building ReTricky

The first part builds ReTricky's own code (the runtime libraries, tools and tests).
The second part, "Building the game code", translates and compiles the game from your
own disc. The game is not runnable yet; that needs the runtime from milestone 1.4.

## What you need

| | Windows | Linux | macOS |
|---|---|---|---|
| Compiler | Visual Studio 2022 or newer, "Desktop development with C++" (add "C++ Clang tools" for the clang preset) | GCC 12+ or Clang 15+ | Xcode command line tools |
| CMake | 3.24 or newer (included with Visual Studio) | 3.24 or newer | 3.24 or newer |
| Ninja | Included with Visual Studio | `ninja-build` package | `brew install ninja` |
| Python | 3.10+ (for the CI checks) | 3.10+ | 3.10+ |

## Build and test

Open a terminal in the ReTricky folder. On Windows, use **Developer PowerShell for VS**
so the compiler is found.

| Platform | Configure | Build | Test |
|---|---|---|---|
| Windows (MSVC) | `cmake --preset windows-msvc` | `cmake --build --preset windows-msvc` | `ctest --preset windows-msvc` |
| Windows (clang-cl) | `cmake --preset windows-clang` | `cmake --build --preset windows-clang` | `ctest --preset windows-clang` |
| Linux (GCC) | `cmake --preset linux-gcc` | `cmake --build --preset linux-gcc` | `ctest --preset linux-gcc` |
| Linux (Clang) | `cmake --preset linux-clang` | `cmake --build --preset linux-clang` | `ctest --preset linux-clang` |
| macOS | `cmake --preset macos` | `cmake --build --preset macos` | `ctest --preset macos` |

Build output goes to `build/<preset>/`, which Git ignores.

**windows-clang:** use the clang-cl that comes with Visual Studio (the "C++ Clang tools"
component). A separately installed LLVM is often older than Visual Studio's C++ library
accepts, which fails with `error STL1000: Unexpected compiler version`. In a Developer
PowerShell, `where.exe clang-cl` should list the Visual Studio copy
(`...\VC\Tools\Llvm\x64\bin\clang-cl.exe`) first.

Presets build in Debug. For a Release build add `-DCMAKE_BUILD_TYPE=Release` to the
configure command.

## Build options

| Option | Default | Meaning |
|---|---|---|
| `RETRICKY_BUILD_TESTS` | `ON` | Build the unit tests |
| `RETRICKY_WARNINGS_AS_ERRORS` | `OFF` | Fail the build on any compiler warning. CI turns this on |
| `RETRICKY_BUILD_RELEASE_GAME` | `OFF` | Build the game without any code from the disc, for a release (see releases.md) |

## Before you push

```
python tools/ci/check_no_game_data.py
clang-format --dry-run --Werror <changed .cpp/.h files>   # version 18, or: pipx run --spec clang-format==18.1.8 clang-format ...
```

CI runs both, plus the build and tests on Windows, Linux and macOS (see `.github/workflows/`).

## Building the game code from your disc

You need your own SSX Tricky (Xbox, USA) disc image, Python 3.10+ and Git.
Everything this produces stays on your machine: `game-data/`, `build/` and
`game/recomp/` are ignored by Git and **must never be committed or shared**,
because they contain the game's files and code translated from it.

Windows example. Open **Developer PowerShell for VS** from the Start menu (a normal
PowerShell window cannot find `cmake`), then `cd` to the ReTricky folder:

```
# 1. Build ReTricky's tools
cmake --preset windows-msvc
cmake --build --preset windows-msvc

# 2. Check the disc and copy its files out (about 3 GB)
.\build\windows-msvc\tools\rtinstall\rtinstall.exe extract "ISO Files\your-xbox-disc.iso" game-data

# 3. Translate the game's executable into C (about 4 minutes; safe to stop and re-run)
python .\tools\lifter\lift.py --xbe game-data\default.xbe --work build\lift

# 4. Compile the translated code
cmake --preset windows-msvc -DRETRICKY_BUILD_GAME=ON
cmake --build --preset windows-msvc
```

Building the game also downloads SDL3 (the window library) the first time, so
it needs an internet connection once. On Linux, SDL3 needs the usual window
system development packages first; see
https://wiki.libsdl.org/SDL3/README-linux#build-dependencies

The launcher (`launcher/`, the settings screen and Play button) builds when
`-DRETRICKY_BUILD_LAUNCHER=ON` is given, as `build-game.bat` does. It downloads
RmlUi (from its Git repository, so Git must be installed) and FreeType the
first time as well. See docs/launcher.md.

After the first time, `build-game.bat` in the ReTricky folder does steps 3 and 4
for you, as an optimised build (preset `windows-msvc-release`, in
`build\windows-msvc-release`; the plain `windows-msvc` preset is a debug build and
runs the game far too slowly to play) (double-click it, or run `build-game.bat run` to start the game as well).
It loads the build tools itself, so a normal Command Prompt or PowerShell works.
`build-changes.bat` builds the same way and, if the build succeeds, commits and
pushes your changes. It takes the commit message from `build\commit-message.txt`
if there is one, or writes one listing what was added, changed and removed, and
it refuses to commit anything from the game disc. `run-game.bat` starts the game.

Then start it from the ReTricky folder:

```
.\build\windows-msvc\game\retricky.exe --game-data game-data
```

For now the game stops at the first Xbox kernel function ReTricky does not
implement yet and says which one. Logs and crash reports go into `logs\`
(ignored by Git). Add `--verbose` to log every kernel call and every file the
game opens.

The game's hard disk (saves, the save icon and its cache drive) goes into
`user-data\` (also ignored by Git). Use `--user-data <folder>` to put it
elsewhere. Deleting the folder is like giving the game a fresh hard disk.

On Linux and macOS, use the matching preset and `/` in paths.

If a ReTricky update changes how the code is translated, run step 3 again: it
redoes only the part that changed (about 2 minutes).

`lift.py` downloads the pinned lifter (xboxrecomp v0.19.0) and checks it against a
fixed hash, so every install translates the game the same way. It writes
`game/recomp/generated/lift.json` with the versions and the hash of every generated
file; two installs from the same disc should have identical `files` lists.
