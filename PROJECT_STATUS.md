# ReTricky — Project status

Last updated: 2026-12-29 · **Version 1.0 is out, for Windows. Next: 1.1**

What the status words mean:

- **Not started**
- **Designed:** documented, not built
- **In progress**
- **Works:** with evidence. "Builds on CI" is never listed as "Works".
- **Tested:** with evidence, and where or by whom

## Summary

SSX Tricky is playable on Windows. The launcher checks the player's own disc image, copies
its files and builds the game from them, and after that starts the game. Menus, videos,
sound, saves and races work, and it is played on a real PC. Version 1.1
adds Discord, the Mods and Community pages and camera presets. Loading maps, outfits and
boards comes in v2.0, and the jukebox later.

## Known issues

- **Aloha Ice Jam:** the roof above the start can glitch in replays. Pictures in between
  two cameras were one cause and are fixed (docs/graphics/3d-drawing.md), but a glitch
  remains. Left for a later update.

## Overview

| Part | Status |
|---|---|
| [Architecture and decisions](#architecture-and-decisions) | Designed |
| [Repository and build system](#repository-and-build-system) | In progress (1.1) |
| [Reading the disc image](#reading-the-disc-image) | In progress (1.2) |
| [XBE parser](#xbe-parser) | In progress (1.3) |
| [Lifter (x86 to C)](#lifter-x86-to-c) | In progress (1.3) |
| [Building the game on the player's PC](#building-the-game-on-the-players-pc) | In progress |
| [Runtime: core and memory](#runtime-core-and-memory) | In progress (1.4) |
| [Runtime: kernel](#runtime-kernel) | In progress (1.4) |
| [Runtime: file system](#runtime-file-system) | In progress (1.4) |
| [Runtime: graphics](#runtime-graphics) | In progress (1.5) |
| [Runtime: audio](#runtime-audio) | Working (1.5) |
| [Runtime: input](#runtime-input) | In progress (1.5) |
| [HD HUD and menus](#hd-hud-and-menus) | In progress |
| [HD textures](#hd-textures) | In progress |
| [Settings](#settings) | In progress |
| [Launcher](#launcher) | In progress |
| [Mods and Discord](#mods-and-discord) | Folder and Discord: working. The rest: designed |
| [CI/CD and packaging](#cicd-and-packaging) | In progress |

Not started: the game layer's patches and its state probes. The probes need reverse
engineering first.

## Foundations

### Architecture and decisions

All decisions, D-001 to D-010, are approved. See [docs/decisions.md](docs/decisions.md).

### Repository and build system

**What works**

- The private repository.
- The CMake build, with presets for Windows (MSVC, clang-cl), Linux (GCC, Clang) and macOS.
- An option that treats warnings as errors, the style settings, and the CI workflows.

**Still missing:** the macOS build has not run yet. It waits for a GitHub runner.

**Tested:** GitHub CI, 2026-12-14. Linux GCC, Linux Clang, Windows MSVC and Windows
clang-cl build, and their unit tests pass.

### Reading the disc image

The `retricky_iso` library and the `rtinstall` tool.

**What works**

- Finds the game partition (XISO and Redump layouts) and lists the files.
- Identifies the USA disc by the SHA-256 of `default.xbe`, and rejects other images with a
  clear message.
- Extracts the files with a `manifest.sha256`, and verifies extracted files.

**Still missing:** a full extraction of the real disc, and the launcher integration
(Phase 2).

**Tested**

- Unit tests on synthetic discs (GCC, Clang, ASan/UBSan, local).
- The real disc on Linux, 2026-12-14: identified, 254 files (3,011,598,392 bytes) listed,
  and a PS2 image rejected.

### XBE parser

The `retricky_xbe` library and `rtinstall xbe`.

**What works:** the certificate, sections, library versions, retail or debug entry point,
and kernel imports. Nothing known is missing for 1.3.

**Tested**

- Unit tests on synthetic XBEs (GCC, Clang, ASan/UBSan, local).
- The real disc, 2026-12-14: title 45410004, 11 sections, 7 libraries, 114 kernel imports
  and entry 0x154218, which matches the spike.

### Lifter (x86 to C)

`tools/lifter/lift.py`.

**What works**

- xboxrecomp v0.19.0, pinned and checked by its hash, in a private Python environment with
  Capstone 5.0.9.
- Steps that carry on where they stopped, and a `lift.json` with versions and the hashes of
  the output.
- The CMake option `RETRICKY_BUILD_GAME`, which compiles the output into a library.

**Still missing:** a try with clang-cl, ARM, and the bundled compiler (D-003).

**Tested with the real disc**

- Linux VM, 2026-12-14: a full run takes about 3.5 minutes, and carrying on after an
  interruption works. Two runs give the same analysis and the same C code. All 8 generated
  files compile with `gcc -O0`, in about 1 minute on 4 cores.
- Windows PC, 2026-12-14: `lift.py` and the `RETRICKY_BUILD_GAME` build succeed
  with MSVC (Build Tools 2026). The output is identical to the one from Linux.

### Building the game on the player's PC

**What works**

- `tools/lifter/build_game_code.py` translates and compiles the game's code as
  `game-code.dll`, which `retricky.exe` loads.
- The launcher runs it after importing the disc.
- `pack-release.bat` packs the zip ([docs/building/releases.md](docs/building/releases.md)).

**Still missing:** a test on a Windows PC that never had developer tools.

**Tested**

- Linux, 2026-12-24: the whole script, run on the real game, took 4.5 minutes on 4 cores,
  and a race ran with the result.
- The packed Windows tools ran under Wine on a small test program, in a folder with an
  accent in its name.
- Installed from the release zip and played on Windows, 2026-12-27.

## Runtime

### Runtime: core and memory

**What works**

- Build information, SHA-256, and logging to the console, to a file and to a list of recent
  lines.
- Crash reports with the game's registers, for Windows exceptions, POSIX signals and fatal
  errors.
- A 4 GiB guest address space, with pages committed and decommitted.

**Still missing:** timing and threads.

**Tested:** unit tests (GCC, Clang, ASan/UBSan, local, 2026-12-14).

### Runtime: kernel

The `retricky_kernel` library loads the XBE and connects all 114 imports. 85 of the 105
kernel functions are implemented. The others stop the game with the function's name and
arguments.

**What works**

- **Threads:** one game thread runs at a time, as on the Xbox's single CPU, with time slices
  of 2 ms. Thread-local storage has the same layout as on the console.
- **Waiting:** events, waits with timeouts, and critical sections. A critical section goes to
  the thread that has waited longest, as it effectively did on the Xbox.
- **Memory:** handles, virtual and contiguous memory, and the pool.
- **Time:** timers and DPCs, clocks and dates.
- **Console settings:** USA, English.
- **Files:** files, folders, volumes, drive letters and questions about the hard disk's
  partitions.
- **SHA-1 hashing**, for the signatures of saved games.

**Still missing:** the graphics, audio and interrupt functions, NtPulseEvent, and completion
routines (APCs) for file access. The USB driver functions are no longer needed: see
[Runtime: input](#runtime-input).

**Tested**

- Unit tests (local, GCC, Clang, ASan).
- The real game on the Linux VM, 2026-12-15: it creates its save folders, writes its save
  icon, picks and formats its cache drive (with a fresh and an existing hard disk), then
  reaches the graphics set-up.

### Runtime: file system

**What works**

- The disc (`\Device\CdRom0`, D:) is the `game-data` folder, read-only.
- The hard disk's partitions are `user-data/harddisk/partition1..5`. Partition 0, with the
  settings and the cache table, is a 512 KiB file.
- Drive letters the game creates (T:, U:, Z:) are followed.
- Upper and lower case make no difference on any system.
- Formatting the cache is accepted without touching the folder on the PC.

**Still missing:** mod overrides (Phase 4), and reading game files from the disc in practice,
as the game had not got that far yet.

**Tested:** unit tests (paths, case, links, wildcards, and opening, reading, writing and
listing through the kernel functions), and the real game on the Linux VM, 2026-12-15.

### Runtime: graphics

ReTricky replaces the game's Direct3D; it does not emulate the graphics chip (decided
2026-12-15, see
[docs/graphics/direct3d-replacement.md](docs/graphics/direct3d-replacement.md)). How the 3D
is drawn is in [docs/graphics/3d-drawing.md](docs/graphics/3d-drawing.md).

**What works: drawing**

- Creating the device, the back buffer, locking vertex buffers, Clear and Present.
- 2D draws (screen-space vertices), with swizzled and DXT textures decoded in
  `game/main/xbox_texture.cpp`.
- An SDL3 window on its own thread. The game keeps pace with the refresh rate, and its other
  threads run while a frame is shown.
- Videos, which the game writes into the back buffer (`Surface_LockRect`), shown full screen.
- 3D draws through the SDL3 GPU API (`game/main/gpu_drawer.cpp`), with a depth and stencil
  buffer. The shaders are HLSL, compiled by SDL_shadercross.
- The game's own vertex shader programs, run on the GPU (`game/shaders/program.vert.hlsl`)
  with the matrices the game passes as vertex attributes (`SetVertexData4f`). Without a GPU
  they run on the processor (`game/main/vertex_program.cpp`).
- The game's pixel shaders (register combiners, four texture stages), carried out by one
  shader of ReTricky's own.
- The game's blending, alpha test, depth and stencil settings.
- SDL's simple renderer, if there is no GPU.
- 22 more functions that would talk to the chip are accepted and ignored.

**What works: wide screens**

- `--aspect 16:9`, `21:9`, `32:9` and so on. The game's own 16:9 TV setting, set to the
  screen's real shape, widens its view and its culling. The 3D scene is stretched across the
  screen, and menus and the HUD stay 4:3 in the middle.
- The race HUD can be spread wider than 4:3 (`--hud-aspect 16:9` or `full`). It keeps that
  shape while the pause and tips menus show. Those stay whole in the middle, with their bars
  reaching the screen's sides.
- The race HUD can be switched off, as a whole or only its countdown, score or timer (Display,
  HUD Settings).
- Menu panels that the game parks at the top and bottom edge between screens are hidden.
- The menus are shown a little larger, as a TV cropped them, with their panels reaching the
  screen's edges, the sides of wide screens too. `--full-menus` keeps them whole.

**What works: picture options**

- The game's gamma ramp, set once at the start and a little darker, is applied as the picture
  is shown.
- The sun's glare can be switched off (`--sun-glare off`).
- Draw distance (`--draw-distance far` or `max`) and field of view (`--field-of-view`).
- Render scale: the picture is drawn larger than the window and shrunk to fit
  (`--render-scale`).
- A borderless full screen (`--borderless`, Alt+Enter).
- Textures use their mip levels and the game's own settings for edges and filters.
  `--sharper-textures` adds 16x anisotropic filtering.
- `--log-flat-draws` logs where menus and the HUD are drawn.

**Still missing:** textures, shaders, drawing; naming the last 14 functions; and on macOS the
window has to be on the main thread.

**Tested, by date**

2026-12-15, Linux VM and a Windows PC:

- The window opens (Direct3D 11 renderer on Windows). The game runs for minutes, drawing but
  not shown yet, and closing the window quits cleanly.

2026-12-16, Linux VM:

- "Checking hard disk" and "loading..." show, then the intro videos play.
- Later: the title menu ("Start Game", "DVD Content", "Press START button") appears after the
  intro. Its 3D background is not drawn yet.
- At night: the title screen's 3D rider and background are drawn, textured, through the game's
  own vertex shaders. There is no depth buffer yet.

2026-12-17, picture:

- Windows main PC, with the SDL GPU API (Direct3D 12): the game reaches a level, but everything
  looks yellow.
- Pixel shaders and render states added. On the Linux VM (software Vulkan) the yellow layer is
  gone, and menus, videos and the title screen draw.
- Windows main PC, evening: the game looks right.
- Windows main PC, night: saving works.

2026-12-17, speed:

- Windows main PC, evening: 12 to 14 frames a second in menus, and 3 in the lounge and races.
- Vertex programs then ran 64 vertices at a time, texture checks became quicker, frame pacing no
  longer halved the frame rate, and the log got timings. Drawing the title screen was about twice
  as fast on the Linux VM.
- The vertex programs moved to the GPU. On the Linux VM the game's drawing time fell from about
  140 to 9 ms a frame. Menus look the same, and the lounge matches a screenshot from Windows.
- Windows main PC, night: the game keeps 55 to 59 frames a second, but the window showed about 32
  at character select and in races. Stepping through the vertex programs on the GPU held it back.
- Each program got a shader of its own, compiled in the background (Windows only for now), and
  the window uses mailbox presentation where available. All of them compiled and were used, but
  races still showed about 25 frames a second.
- The pixel shader's registers moved out of an array, which GPUs handle slowly. A test with a
  small window showed that the cost is per pixel: 50 to 60 frames a second in a race at 640 x 480,
  about 30 at 1280 x 960.
- Each of the game's pixel shaders got a shader of its own as well (Windows only for now). Races
  then ran at 49 to 57 frames a second, with the GPU nearly idle. The rest of the time went to the
  game thread handing over draws (9 to 10 ms a frame) and to new vertex shaders, which took
  seconds to compile.
- Vertex shaders are now written for the draw's input formats, compiled up to four at a time, and
  saved in `user-data/shader-cache` for later runs. A draw takes less processor work, about half
  on the Linux VM's title screen. The log shows the longest frame and the time spent making
  pipelines, to find the occasional short stutter. Not yet measured on Windows.

2026-12-20, wide screens on the Windows main PC:

- 16:9, 21:9 and 32:9 are drawn wide, but riders and scenery vanished at the sides, because the
  game still culled for 4:3. The game's wide-TV setting is now used for that. On the Linux VM the
  32:9 title screen keeps its proportions.
- Evening: 21:9 and 32:9 look right. Riders and scenery stay on screen out to the edges, at 59
  frames a second.
- Later: menu panels reach the screen's edges too, shown larger, as a TV cropped them. Three faults
  showed: faint seams at the panels' edges, a darker line through the see-through race menus where
  the edge areas overlapped them, and the boost bar split from the score with the HUD spread wide.
  All are fixed since.
- The next test showed full-height lines at the old 4:3 edges of menus, where the edge areas
  overlapped the see-through shade over the menus. Fixed.
- Then: a light line at the edge of solid panels, the dark strips beside the race's pause menu, and
  the boost bar still splitting when it reached into the middle. Fixed since, not yet tested.

2026-12-21:

- Gamma ramp, mip levels and texture settings added, and checked with a GPU test program (software
  Vulkan).
- Windows main PC: 56 to 59 frames a second. About 30% of the textures have mip levels, and the
  gamma ramp makes the picture about 13% darker, as on the Xbox.
- Draw distance, field of view, render scale and borderless full screen added, not yet tested. In
  the GPU test program, a render scale of 400% shrinks to an even average.

### Runtime: audio

ReTricky replaces the game's DirectSound; it does not emulate the audio chip (decided
2026-12-15). See [docs/game/sound.md](docs/game/sound.md).

**What works**

- All 16 DirectSound functions the game calls are replaced
  (`game/main/replaced_directsound.cpp`).
- The game mixes its own sound into six looping 16-bit buffers, one per speaker of a 5.1 system.
  ReTricky reads them as the sound device asks for more, mixes them down to stereo through SDL3,
  and moves their play position on by what it read.

**Still missing:** Xbox ADPCM sounds (none played so far), surround output, a volume setting, and
names for 4 buffer methods.

**Tested**

- Linux VM, 2026-12-20: the intro videos and the title music, recorded through SDL's disk output,
  are real sound without clipping.
- Windows, 2026-12-20: menus, videos and a full Merqury City race sound right and stay in sync. The
  game played no other kind of sound.

### Runtime: input

ReTricky replaces the game's controller functions instead of emulating the Xbox's USB chip
(decided 2026-12-15). `lift.py` leaves the replaced functions out of the translation
(`REPLACED_FUNCTIONS`), and `game/main/replaced_functions.cpp` supplies them.

**What works**

- XInitDevices, XGetDevices, XGetDeviceChanges, XInputOpen, XInputClose, XInputGetCapabilities,
  XInputGetState and XInputSetState (rumble), answered from SDL3 gamepads and the keyboard
  (`game/main/game_input.cpp`).
- Port 1 always has the keyboard. The first gamepad also drives port 1, further ones ports 2 to 4.
- Every key and button can be changed in the launcher and the F1 menu (`input/`,
  [docs/game/settings.md](docs/game/settings.md)).
- Controller profiles: Xbox, Xbox Alt, Xbox 360, PS2, GC, GC Alt and Switch. Each has its own button
  names and pictures (`assets/icons`), also shown in the game
  (`game/main/controller_pictures.h`), and keeps its own changes to the buttons.
- Every profile plays like the PS2 version: L1 and R1 grab, Triangle is the modifier and one button
  boosts ([docs/game/grabs.md](docs/game/grabs.md)).

The keyboard's first layout:

| Key | Xbox controller |
|---|---|
| Arrow keys | Left stick |
| Enter | Start |
| Tab | Back |
| Space | A |
| Escape | B |
| E | X |
| R | Y |
| Q | White |
| F | Black |
| Left Shift, Left Ctrl | Triggers |

**Still missing:** memory units, and pictures for a Switch controller.

**Tested:** the real game on the Linux VM, 2026-12-16: it opens the controller in port 1, and
pressing Start or A skips the intro videos. Real gamepads have not been tried on Windows yet.

## Pictures

### HD HUD and menus

**What works**

- With `display.menus` and `display.hd_text` (both on by default; Menus and Text in the launcher
  and F1 menu), the player's own pictures and letters in `user-data/pictures` are shown in the
  menus and the race HUD in place of the game's
  ([docs/graphics/own-pictures.md](docs/graphics/own-pictures.md)).
- ReTricky's own versions of the three letter sheets (`assets/letters`) come with it, in
  `mods/ui/letters/ReTricky`, and are shown where the player has none.
- `save-original-pictures.bat` saves the game's own pictures to draw from.

**Still missing:** the other new pictures are still to be drawn. The title screen has a picture of
its own; other art in the 3D world stays as it is.

**Tested:** unit test, and a Linux container (software Vulkan), 2026-12-24. Not yet on Windows.

### HD textures

Texture packs, such as Bl4ckH4nd's for the PS2. No pack is part of ReTricky.

**What works**

- Packs are read from folders in `mods/texturepacks`, without importing them (`textures/`,
  [docs/graphics/hd-textures.md](docs/graphics/hd-textures.md)). Players can make their own.
- `display.texture_pack` (Texture Pack in the launcher and F1 menu) chooses one. Bl4ckH4nd's
  covers 1,863 of the game's textures.

**Still missing:** a test on a real graphics card.

**Tested:** unit tests, with small packs made for them, 2026-12-27. The whole of Bl4ckH4nd's pack
was last looked at when it was still imported: menus, riders, the Trick Book and a Garibaldi race in
a Linux container (software Vulkan), 2026-12-24. On Windows, 2026-12-27, all 1,863 of its textures
were found in the folder, and each of the 94 that were tried could be read. Not yet seen in the game
from the folder.

## Settings and launcher

### Settings

The settings file is `user-data/game.toml`
([docs/game/settings.md](docs/game/settings.md)). The game and the launcher share the code for it
(`settings_file` in `runtime/core`, `game_settings` in `settings/`).

**What works**

- The game reads the file when it starts, and writes it with the defaults if it is missing. The
  launcher edits it.
- **Picture:** screen shape, HUD shape, TV-style menus, sun glare, screen-edge pieces, sharper
  textures and draw distance.
- **Cheats:** unlock everything, full and broken stats, always TRICKY and always boost
  ([docs/game/cheats.md](docs/game/cheats.md)).
- **Other:** skip the intro videos, and show the frame rate.
- The launcher and the F1 menu sort them into the same tabs: Display, Graphics, Gameplay,
  Controls, Misc, where buttons open the folders with screenshots, saved games and logs, and
  Presets, which keeps three sets of all the settings to switch between
  ([docs/game/settings-menu.md](docs/game/settings-menu.md)).
- Command-line options win over the file. Unknown settings and wrong values are logged with their
  line number and ignored.

**Still missing:** one schema for every option, and the move to the settings folder of each user.

**Tested**

- Unit tests (reading, comments, mistakes).
- Linux VM, 2026-12-21: the defaults are written on the first start. An edited file (32:9, 16:9 HUD)
  gives a 3.56:1 scene and a HUD moved by 107 game pixels. A misspelt value and an unknown setting
  are logged. `--aspect 16:9` wins over the file.
- Linux VM, 2026-12-24: full and broken stats, up to 200 points, checked in the running game, in the
  rider menu and on a race's riders, and always TRICKY in scripted races. Not yet on Windows.

### Launcher

`retricky-launcher` (`launcher/`, [docs/launcher.md](docs/launcher.md)), made with RmlUi 6.3 and
FreeType on SDL3's 2D renderer.

**What works: the screens**

- A window of 16:9, at most two thirds of the screen's height.
- A dark bar along the top, in the colour of the background on show. It holds the tabs (Home,
  Community, Mods and Settings), the logo, and the site buttons with
  icons.
- The home screen, with the What's New box (the notes of the latest release on GitHub), Start Game and Quit.
- The settings screen, on a dark see-through card over the background, with sliders, a Save button
  and a Controls tab for keys and controller. Its last tab is Presets.
- Notices at the bottom right, and the snowflake icon.

**What works: starting and installing**

- Start Game starts the game and hides the launcher until it closes.
- Without `game-data` that button says Insert Disk, and leads to where the player's disc image is
  checked and imported, with a progress bar (as `rtinstall extract` does).

**What works: looks**

- The background comes from ReTricky's own pictures (`assets/backgrounds`) or the player's, in
  `user-data/theme/backgrounds`: a different one each time the launcher opens. The Community tab has its
  own, without riders (`assets/backgrounds/community`).
- Beside the settings it shows a picture of what the choice looks like (`assets/previews`).
- The player's own characters, quotes and fonts are used from `user-data/theme` too. Fonts come from
  the computer; none are shipped.

**What works: updates** (only in releases, `RETRICKY_SELF_UPDATE`)

- When it opens, the launcher looks for ReTricky's latest GitHub release, and offers a newer one.
- One press of Update downloads it, checks its SHA-256, puts it in place and restarts. If that fails,
  everything is put back.

**What works: the Community tab**

- TrickyHub's mods for ReTricky, with search, kinds, sorting and details. Download puts one in its folder
  in the mods folder.
- The Community Feed: the creators' videos and Shorts about the game, and TrickyHub's gallery.
- Signing in to TrickyHub through the web browser, with the player's name, picture and menu afterwards.
- What was fetched is kept, so the tab also works without a network.

**Still missing:** loading maps, outfits and boards (v2.0). Signing in and the gallery need the version of TrickyHub that has both.

**Tested**

- Linux container (software Vulkan), 2026-12-21: both screens are drawn as intended, and clicks
  change and save the settings. A file that is not a disc image is refused with a clear message. A
  real import has not been run from the launcher yet.
- The updater found, checked and installed a test release from local files, and left `user-data`
  alone.
- Windows, 2026-12-21: built and opened.

## Mods and Discord

| Part | Status | Notes |
|---|---|---|
| Mods folder | Working | See below |
| Mods screen in the launcher | Working | Lists mods and switches them on and off. Title screens (also in rotation) and camera presets work in the game. Maps, outfits, boards and UI packages do from v2.0 |
| Mod core | Designed | — |
| Textures | Designed | Texture format unverified |
| Models | Designed | Model format unverified |
| JUKEBOX | Designed | Music hook unverified |
| Maps | Designed | Course loading unverified |
| GameBanana downloads | Planned | See below |
| GameLink IPC | Started | One file that says what is being played ([docs/discord.md](docs/discord.md)) |
| Discord presence | Working | Off until the player turns it on ([docs/discord.md](docs/discord.md)) |

**Mods folder:** `mods`, beside the game, is made by the launcher and left alone by updates
([docs/game/mods.md](docs/game/mods.md)). `ui/title/titlescreen.png` in it replaces the title screen,
and `ui/letters/ReTricky` holds ReTricky's own letters, which updates do replace.
`ui/camera` holds camera presets. Both are also found inside UI mods from the Community page. The other folders are only listed on the Mods screen, until v2.0.

**GameBanana downloads:** browse, download and update mods from GameBanana in the Mod Manager
(planned since 2026-12-15).

## CI/CD and packaging

**CI/CD, in progress:** `validate.yml` and `build.yml` run on GitHub, and are green on two Linux and
two Windows builds. The macOS job waits for a runner. The check for game data was verified locally: it
rejects a `.big` file.

**Packaging, designed:** the approach without signing, or with ad-hoc signing (D-009), is still to be
documented.

## Platforms

| Platform | Status | Testers |
|---|---|---|
| Windows x64 | Released from 1.0 on | The project |
| Linux x64 / Steam Deck | Test version with 1.0, not played on a real PC yet | None yet |
| macOS, Apple silicon and Intel | Test version with 1.0, the game itself not played on a Mac yet | None yet |

## Game modes (original content)

| Mode | Boots | Playable | Verified by |
|---|---|---|---|
| World Circuit | — | — | — |
| Single Event (Race / Showoff) | — | — | — |
| Practice / Freeride | — | — | — |
| Time Challenge | — | — | — |
| Two-player split screen | — | — | — |

*(Mode list to be confirmed against the actual game menus during Phase 1.)*

## Planned for later

- **First person camera**: set aside for now. Its code is kept, and
  `kFirstPersonReady` in `settings/include/retricky/settings/game_settings.h`
  switches it on.
- **SSX 1 in-game cameras**: explore whether the camera views of the first SSX can
  be offered as camera choices. Not started.
