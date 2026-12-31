# ReTricky Architecture

> This is the plan of 2026-12-14 that ReTricky was built from. Version 1.0 has the game, the
> launcher and the updater. The mod and music parts are not built yet.
> [PROJECT_STATUS.md](PROJECT_STATUS.md) says what works.

ReTricky is a game project first, a launcher second and a modding platform third. The three are designed together here and built in that order.

## 1. Guiding rules

1. **Nothing from the original game ships with ReTricky.** No disc image, no game code (original or translated), no textures, models, music, video, voice, character art or text. Everything game-derived is produced on the user's machine, from the user's own USA Xbox disc image, at install time.
2. **ReTricky's own code is written by us.** OpenTricky (GPL-3.0) and other community projects are studied for *behaviour and requirements only*. No source, functions, classes or file layouts are copied. Any third-party library is listed in `docs/decisions.md` with its licence and is used only after approval.
3. **The original game is the foundation.** Default settings reproduce the original Xbox experience. Every PC extra is an option, off in the "Original Xbox" preset.
4. **Components talk through documented interfaces only**: files with a schema, or a versioned IPC protocol. No component reads another's private state.
5. **No claim without evidence.** A feature is "working" only when a test or a recorded manual check says so (see `PROJECT_STATUS.md`).

## 2. The components

```
                 ┌──────────────────────────── user's machine ─────────────────────────────┐
                 │                                                                          │
  user's ISO ──► │  rtinstall (install pipeline)                                            │
                 │    verify ISO ─► extract files ─► lift default.xbe ─► compile game ──┐   │
                 │                     │                                                │   │
                 │                     ▼                                                ▼   │
                 │            game-data/ (original files,              retricky-game executable
                 │             never redistributed)                    (built locally, never shipped)
                 │                                                                          │
                 │  ┌───────────── Launcher ─────────────┐      GameLink IPC     ┌─────────┴────────┐
                 │  │ UI (skin)                          │◄────────────────────►│ Game process      │
                 │  │ services: install, update,         │  (local socket,       │  runtime (gfx,    │
                 │  │   settings, mods, presence         │   versioned JSON)     │  audio, input,    │
                 │  └──────┬───────────────┬─────────────┘                       │  kernel, VFS)     │
                 │         │               │ writes                              │  mod loader       │
                 │         │ Discord IPC   ▼                                     │  state probes     │
                 │         ▼        settings/*.toml, mods/loadplan.json ────────►│                   │
                 │   Discord client                         (read at start)      └───────────────────┘
                 └──────────────────────────────────────────────────────────────────────────┘
```

| Component | Lives in | Responsibility | Talks to |
|---|---|---|---|
| **Install pipeline** (`rtinstall`) | `tools/` | Verify ISO, extract files, lift and compile the game | Called by the launcher (or CLI) |
| **Lifter** | `tools/lifter/` | Turn `default.xbe` x86 code into portable C | Called by the install pipeline |
| **Game code library** | `game/library/` | The translated code as a library built on the player's PC, so a release holds nothing from the disc | Loaded by `retricky.exe` through `game_code_interface.h` (docs/building/releases.md) |
| **Runtime** | `runtime/` | Everything the Xbox provided: memory, kernel calls, Direct3D 8 / GPU, audio, input, file system | Linked into the game executable |
| **Game layer** | `game/` | Game-specific glue: function patches, PC improvements, state probes, mod hook points | Runtime, mod loader, GameLink |
| **Mod core** | `modding/core/` | Manifests, validation, dependencies, conflicts, load order, the load plan | Used by launcher (to manage) and game (to load) |
| **Mod types** | `modding/types/` | Models, textures, JUKEBOX music, maps: each a plugin to mod core | Mod core |
| **Mod choices** | `modding/` | Which mods are on, and which title screens take turns; finds presets and title screens in UI mods; reads JSON files | Settings, launcher, game |
| **Textures** | `textures/` | Find and read HD texture packs; read and write BC7 pictures | Settings (finds), game (reads) |
| **Settings** | `settings/` | One schema for every option; read, validate, migrate | Launcher (edits), game (reads) |
| **Input names** | `input/` | Names and texts for keys and controller buttons; waiting for the player to press one | Launcher, game |
| **GameLink** | `ipc/` | Versioned local IPC between game and launcher | Game, launcher |
| **Presence** | `integrations/discord/` | Turns GameLink state into Discord Rich Presence | Launcher, Discord |
| **Launcher** | `launcher/` | Install, launch, settings, mods, updates, news, skin | Everything above via its services |

## 3. How the pieces communicate

### 3.1 Launcher → game: files at start-up

The launcher never patches the game while it runs.

Before launch it writes:

* `settings/game.toml`: every game setting, validated against the schema.
* `mods/loadplan.json`: the resolved list of active mods, in load order, with each file override it causes. The game does not resolve dependencies or conflicts; it only applies the plan.

It then starts the game with `--settings <path> --loadplan <path> --gamelink <endpoint>`.

The game can also be run without the launcher: it falls back to defaults and an empty load plan, and logs that it did so.

For now (2026-12-21), before the per-user settings folder exists, the game reads `user-data/game.toml` itself, written with the defaults if missing (docs/game/settings.md); command-line options win over it.

The first launcher, `retricky-launcher` beside the game `retricky` (the names above come later), edits that same file through the shared `settings/` library and starts the game with `--game-data` and `--user-data` (docs/launcher.md).

### 3.2 Game ↔ launcher: GameLink IPC

A small, versioned protocol over a local socket (named pipe on Windows, Unix domain socket on Linux and macOS). Messages are newline-delimited JSON.

* **Game → launcher:** `hello` (protocol and build version), `state` (menu / mode / course / character / players), `log` (warnings the launcher should surface), `bye`.
* **Launcher → game:** `hello`, `ping`, and later, settings that are safe to change live (for example volumes).
* For now, only the part of `state` that Discord needs exists: the game writes it to a small file, `user-data/now-playing.toml`, and the launcher looks at it while the game runs (docs/discord.md).
* The game sends state **only when it changes**, from a background thread, through a lock-free queue. The game thread never waits on IPC. If the launcher is not listening, messages are dropped and the game carries on.

### 3.3 Launcher → Discord

The launcher's presence service is the only code that talks to Discord. It turns GameLink `state` messages into Rich Presence activity, using Discord's local IPC socket. When the GameLink connection closes (the game exits or crashes), the activity is cleared. The game process never loads Discord code.

### 3.4 Game → files: the virtual file system and mod loader

Every file the game opens goes through the runtime's virtual file system (VFS):

1. The VFS checks the load plan's override table for that path.
2. If a mod overrides it, the mod's file is opened instead (after the mod type's validator has accepted it at install time).
3. Otherwise the original file from `game-data/` is opened.

Mod types that need more than file replacement (adding a new map without replacing an existing course, adding JUKEBOX tracks, adding a character model to a selector) use **hook points** in the game layer: named, documented places where the game asks the mod loader "is there anything extra here?". Each hook point is listed in `docs/modding/hooks.md` (to be written in Phase 4) and covered by a test.

## 4. Process and data layout on the user's machine

Paths are resolved by `runtime/platform`, never hardcoded:

| Purpose | Windows | Linux | macOS |
|---|---|---|---|
| Install (launcher, runtime, toolchain) | `%LOCALAPPDATA%\ReTricky\app` or chosen folder | `~/.local/share/retricky/app` or AppImage / Flatpak | `/Applications/ReTricky.app` |
| Built game + extracted data | `%LOCALAPPDATA%\ReTricky\game` (configurable) | `$XDG_DATA_HOME/retricky/game` | `~/Library/Application Support/ReTricky/game` |
| Settings | `%APPDATA%\ReTricky\settings` | `$XDG_CONFIG_HOME/retricky` | `~/Library/Application Support/ReTricky/settings` |
| Mods | `<data>/mods` (configurable) | same | same |
| Saves | `<data>/saves` | same | same |
| Logs | `<data>/logs` | `$XDG_STATE_HOME/retricky/logs` | `~/Library/Logs/ReTricky` |

A **portable mode** (a `portable.txt` next to the launcher) keeps everything beside the launcher.

## 5. Technology choices (proposed, see `docs/decisions.md`)

| Area | Proposal | Why |
|---|---|---|
| Language | C++20 for runtime, launcher and mod core; C for lifted game code; Python 3 for the offline lifting tools | One systems language across all shipped parts; generated C compiles everywhere |
| Build | CMake + Ninja, `CMakePresets.json` per platform | Standard, cross-platform, works with every IDE |
| Window, input, audio, GPU | SDL3 (zlib licence), including SDL_GPU | One dependency covers Windows, Linux and macOS; native D3D12, Vulkan and Metal; wide controller support |
| HD HUD and menus | The player's own PNG files, and ReTricky's own letters | See [5.1](#51-hd-hud-and-menus) |
| HD textures | Read from the player's texture packs, shown as BC7 | See [5.2](#52-hd-textures) |
| Game vertex programs | Run on the GPU | See [5.3](#53-the-games-vertex-programs) |
| Shaders | HLSL, compiled by SDL_shadercross into SPIR-V, DXIL and MSL | See [5.4](#54-shaders) |
| Launcher UI | RmlUi (MIT) on SDL3, fully custom skin | HTML/CSS-like layouts make the orange SSX-style look easy to iterate; small and portable |
| Settings, manifests | TOML (toml++, MIT) | Human-editable, supports comments |
| IPC, load plan | JSON (one small JSON library, to be chosen) | Easy to debug, easy for other tools to read |
| Recompiler | **Decision needed**, see `docs/decisions.md` D-001 | Largest single choice in the project |

### 5.1 HD HUD and menus

Chosen 2026-12-24.

The player's own PNG files in `user-data/pictures` take the place of the game's letters and 2D pictures, by names ReTricky gives them (`game/main/game_pictures.cpp`, `own_pictures.cpp`; see [docs/graphics/own-pictures.md](docs/graphics/own-pictures.md)). ReTricky's own letters come with it, in `mods/ui/letters/ReTricky` beside the program. Without a file the game's own is shown.

**Why:** pictures enlarged by a small neural network were tried first and taken out: photos looked smeared, and letters no better.

Nothing from the game's disc ships: the originals are saved from the player's own copy, on their PC.

### 5.2 HD textures

Chosen 2026-12-24.

The game reads texture packs from folders in `mods/texturepacks`. For packs made for the PS2, a list pairs the files with the Xbox's textures (`textures/`, `assets/texture-packs/`, `game/main/hd_textures.cpp`; see [docs/graphics/hd-textures.md](docs/graphics/hd-textures.md)). What is prepared from them is kept as BC7 in `user-data/texture-cache`, with ReTricky's own code to read and write it.

**Why:** packs were first imported in the launcher. Since 2026-12-27 they are only put in a folder, so that players can make their own and switch between them. The PS2 pack is someone else's work, so ReTricky ships only the list. BC7 takes a quarter of the graphics card's memory.

The game's textures and the PS2's are in the same order, so they could be paired without guessing.

### 5.3 The game's vertex programs

Chosen 2026-12-17.

One shader of ReTricky's own runs them on the GPU: it steps through the game's program for each vertex (`game/shaders/program.vert.hlsl`). The processor version (`game/main/vertex_program.cpp`) is kept for machines without a GPU and for checking.

On Windows each program, and each of the game's pixel shaders, also gets a shader of its own:

* It is written from the program's instructions or the pixel shader's settings (`game/main/program_shader.cpp`, `combiner_shader.cpp`).
* It is compiled in the background with the shader compiler that is part of Windows.
* It is saved in `user-data/shader-cache` for later runs (`program_shader_cache.cpp`).

**Why:** the processor could not keep up with the lounge and races. Then stepping through instructions on the GPU limited the window to about 32 frames a second in races.

### 5.4 Shaders

Chosen 2026-12-16.

They are written in HLSL. `tools/shaders/compile_shaders.py` compiles them with SDL_shadercross (zlib; it uses DXC and SPIRV-Cross) into SPIR-V, DXIL and MSL. The compiled files are kept in `game/shaders/compiled/`.

**Why:** they are written once for every GPU interface, and normal builds need no shader tools.

## 6. What is deliberately not in the design

* No online services run by ReTricky. Update checks read GitHub Releases; nothing else leaves the machine unless the user opts in (Discord).
* No telemetry. Bug reports are zipped locally and attached by the user.
* No runtime code injection or DLL patching of an original executable. The game is rebuilt from source; mods are data plus declared hook points.

## 7. Related documents

* `PROJECT_STATUS.md`: what exists, what works, what has been tested.
* `docs/decisions.md`: architecture decisions, proposed and approved.
