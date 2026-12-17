# ReTricky — Project status

Last updated: 2026-12-15 · Phase: **1 — milestones 1.1–1.3 done; milestone 1.4 (runtime skeleton) part 3 and controller set-up ready for review**

Status values: **Not started** · **Designed** (documented, not built) · **In progress** · **Works** (with evidence) · **Tested** (evidence + where/who).
"Builds on CI" is never listed as "Works".

## Summary

The game's code is translated from the user's own disc, compiled, and linked with ReTricky's runtime into a `retricky` executable. It starts the game, which creates its threads, allocates memory, sets up timers, reads the console settings, creates its save folders and save icon on the virtual hard disk and sets up its cache drive, and starts its controller support (replaced by ReTricky's own: no controller is plugged in yet). It then creates its Direct3D device, which is now ReTricky's own (milestone 1.5, started): the game's Direct3D calls are accepted but nothing is drawn yet. Its sound is ReTricky's own DirectSound too: silent for now, but sounds report playing and finishing on time. The game then keeps running: it loads its language, font, front-end texture, audio configuration and character files and draws. A window opens (SDL3) and shows the game's 2D screens: its "Checking hard disk" and "loading..." text appear, drawn with the game's own font texture. It then loads its front-end models and textures behind the "loading..." screen and plays the EA logo and SSX Tricky intro videos, which are shown in the window. 3D models are drawn through the game's own vertex shaders, run on the GPU, and the window draws through the SDL3 GPU API with a depth buffer, the game's own pixel shaders (register combiners, up to four textures) and its blending, alpha test, depth and stencil settings. Culling and fog are next.

## Subsystems

| Subsystem | Status | What works | What's incomplete | Tested on |
|---|---|---|---|---|
| Architecture & decisions | Designed | All decisions D-001–D-010 approved | — | — |
| Repository & build system | In progress (1.1) | Private repo created; CMake build with presets for Windows (MSVC, clang-cl), Linux (GCC, Clang) and macOS; warnings-as-errors option; style config; CI workflows written | macOS build not yet run (waiting for a GitHub runner) | GitHub CI 2026-12-14: Linux GCC, Linux Clang, Windows MSVC, Windows clang-cl build + unit tests pass |
| ISO verification & extraction | In progress (1.2) | `retricky_iso` library + `rtinstall` tool: finds the game partition (XISO and Redump layouts), lists files, identifies the USA disc by `default.xbe` SHA-256, rejects other images with a clear message, extracts with a `manifest.sha256`, verifies extracted files | Full extraction of the real disc not yet run; launcher integration (Phase 2) | Unit tests on synthetic discs (GCC, Clang, ASan/UBSan, local). Real disc on Linux: identify OK, 254 files / 3,011,598,392 bytes listed, PS2 image rejected (2026-12-14) |
| XBE parser | In progress (1.3) | `retricky_xbe` library + `rtinstall xbe`: certificate, sections, library versions, retail/debug entry point, kernel imports | Nothing known missing for 1.3 | Unit tests on synthetic XBEs (GCC, Clang, ASan/UBSan, local). Real disc: title 45410004, 11 sections, 7 libraries, 114 kernel imports, entry 0x154218, matching the spike (2026-12-14) |
| Lifter (x86 → C) | In progress (1.3) | `tools/lifter/lift.py`: pinned xboxrecomp v0.19.0 (hash-checked), private Python env with capstone 5.0.9, resumable steps, `lift.json` with versions and output hashes. `RETRICKY_BUILD_GAME` CMake option compiles the output into a library | clang-cl not yet tried; ARM; bundled compiler (D-003) | Real disc, Linux VM, 2026-12-14: full run ~3.5 min, resume after interruption works, two runs give identical analysis and identical C output; all 8 generated files compile with gcc -O0 (about 1 min on 4 cores). Owner's Windows PC, 2026-12-14: lift.py + RETRICKY_BUILD_GAME build with MSVC (Build Tools 2026) succeeds; output identical to the Linux run |
| Install-time toolchain | Designed | Build cost measured with gcc | Choose clang vs zig cc; bundle | — |
| Runtime: core / memory | In progress (1.4) | `retricky_core`: build info, SHA-256, logging (console + file + recent lines), crash reports (Windows exceptions, POSIX signals, fatal errors) with the game's registers, 4 GiB guest address space with page commit/decommit | Timing, threads | Unit tests (GCC, Clang, ASan/UBSan, local, 2026-12-14) |
| Runtime: kernel | In progress (1.4) | `retricky_kernel`: XBE loading, all 114 imports connected; 85 of 105 kernel functions implemented: threads (one game thread runs at a time, as on the Xbox's single CPU, with 2 ms time slices), thread-local storage (same layout as the console), events, waits with timeouts, critical sections (handed to the longest-waiting thread on release, as the Xbox effectively did), handles, virtual/contiguous memory and pool, timers and DPCs, clocks and dates, console settings (USA, English), files, folders, volumes, drive letters, hard-disk partition queries, SHA-1 hashing (save-game signatures). Unimplemented ones stop with the function's name and arguments | Graphics/audio/interrupt functions (the USB driver functions are no longer needed: see input), NtPulseEvent, completion routines (APCs) for file I/O | Unit tests (local, GCC/Clang/ASan). Real game, Linux VM, 2026-12-15: creates its save folders, writes its save icon, picks and formats its cache drive (fresh and existing hard disk), then reaches graphics set-up |
| Runtime: VFS | In progress (1.4) | Xbox device paths mapped to host folders: disc (`\Device\CdRom0`, D:) to `game-data`, read-only; hard-disk partitions to `user-data/harddisk/partition1..5`, partition 0 (settings and cache table) to a 512 KiB file. Drive letters the game creates (T:, U:, Z:) are followed. Case-insensitive lookup on every host. Cache formatting is accepted without touching the host folder | Mod overrides (Phase 4), reading game files from the disc in practice (the game has not got that far yet) | Unit tests (paths, case, links, wildcards, open/read/write/list through the kernel functions). Real game, Linux VM, 2026-12-15 |
| Runtime: graphics | In progress (1.5) | Approach decided 2026-12-15: replace the game's Direct3D (not emulate the graphics chip), see docs/graphics/direct3d-replacement.md. Device creation, back buffer and vertex buffer locking replaced; Clear, Present and 2D draws (screen-space vertices, swizzled and DXT textures decoded in game/main/xbox_texture.cpp) are shown in an SDL3 window (its own thread; game paced to the refresh rate, with the game's other threads running while a frame is shown); videos the game writes into the back buffer (Surface_LockRect) are shown full screen; 3D draws run the game's own vertex shader programs on the GPU (game/shaders/program.vert.hlsl; on the processor, game/main/vertex_program.cpp, if there is no GPU) with the matrices the game passes as vertex attributes (SetVertexData4f), then drawn through the SDL3 GPU API with a depth and stencil buffer (game/main/gpu_drawer.cpp; shaders in HLSL compiled by SDL_shadercross, see docs/graphics/3d-drawing.md), with the game's pixel shaders (register combiners, four texture stages) carried out by one shader of ReTricky's own, and its blending, alpha test, depth and stencil settings, or SDL's simple renderer if there is no GPU; 22 more functions that would talk to the chip are accepted and ignored | Textures, shaders, drawing; naming the last 14 functions; macOS needs the window on the main thread | Real game, Linux VM and the user's Windows PC, 2026-12-15: window opens (Direct3D 11 renderer on Windows), the game runs for minutes drawing (not shown yet) and closing the window quits cleanly. Linux VM, 2026-12-16: "Checking hard disk" and "loading..." screens, then the intro videos play. 2026-12-16 later: the title menu ("Start Game", "DVD Content", "Press START button") appears after the intro; its 3D background is not drawn yet. 2026-12-16 night: the title screen's 3D rider and background are drawn, textured, through the game's own vertex shaders (no depth buffer yet). Windows main PC, 2026-12-17: SDL GPU (Direct3D 12), reaches a level, but everything looks yellow. 2026-12-17 later: pixel shaders and render states added; on the Linux VM (software Vulkan) the yellow layer is gone and menus, videos and the title screen draw. Windows main PC, 2026-12-17 evening: the game looks right, but runs at 12 to 14 frames a second in menus and 3 in the lounge and races. Speed work the same evening (vertex programs run 64 vertices at a time, quicker texture checks, frame pacing no longer halves the frame rate, timing in the log): drawing at the title screen about twice as fast on the Linux VM. Then the vertex programs moved to the GPU (game/shaders/program.vert.hlsl; the processor version stays for machines without a GPU): on the Linux VM the game's drawing time fell from about 140 to 9 ms a frame, menus look the same, and the lounge matches the user's screenshot. Windows main PC, 2026-12-17 night: saving works; the game keeps 55 to 59 frames a second, but the window showed about 32 at character select and in races, limited by stepping through the vertex programs on the GPU. Each program now gets a shader of its own, compiled in the background (Windows only for now; see docs/graphics/3d-drawing.md), and the window uses mailbox presentation where available. Measured the same night: all program shaders compiled and were used, but races still showed about 25 frames a second, so the GPU's time goes elsewhere; the pixel shader's registers were then moved out of an array, which GPUs handle slowly. Not yet measured on Windows |
| Runtime: audio | In progress (1.5) | Approach decided 2026-12-15: replace the game's DirectSound (not emulate the audio chip). All 16 DirectSound functions the game calls are replaced (`game/main/replaced_directsound.cpp`): buffers are created, given data, played, stopped and report status and position on time, without sound | Mixing and output through SDL3, Xbox ADPCM decoding, volume and mix bins; naming 4 buffer methods | Real game, Linux VM, 2026-12-15: creates DirectSound and its buffers and keeps running (30 s test) |
| Runtime: input | In progress (1.5) | Approach decided 2026-12-15: ReTricky replaces the game's controller functions instead of emulating the Xbox USB chip. `lift.py` leaves the replaced functions out of the translation (REPLACED_FUNCTIONS) and `game/main/replaced_functions.cpp` supplies them. Done: XInitDevices, XGetDevices, XGetDeviceChanges, XInputOpen, XInputClose, XInputGetCapabilities, XInputGetState and XInputSetState (rumble), answered from SDL3 gamepads and the keyboard (`game/main/game_input.cpp`). Port 1 always has the keyboard (arrows: left stick, Enter: Start, Space: A, Escape: B, E: X, R: Y, Q: white, F: black, Left Shift / Left Ctrl: triggers, Tab: Back); the first gamepad also drives port 1, further ones ports 2 to 4 | Key and button settings (launcher), memory units | Real game, Linux VM, 2026-12-16: the game opens the controller in port 1 and pressing Start/A skips the intro videos. Real gamepads not yet tried on Windows |
| Game layer: patches | Not started | — | — | — |
| Game layer: state probes | Not started | — | Needs reverse engineering | — |
| Settings | Designed | — | — | — |
| Launcher | Designed | — | Art sources, font choice | — |
| GameLink IPC | Designed | — | — | — |
| Mod core | Designed | — | — | — |
| Mods: textures | Designed | — | Texture format unverified | — |
| Mods: models | Designed | — | Model format unverified | — |
| Mods: JUKEBOX | Designed | — | Music hook unverified | — |
| Mods: maps | Designed | — | Course loading unverified | — |
| Mods: GameBanana downloads | Planned | — | Browse, download and update mods from GameBanana in the Mod Manager (requested 2026-12-15; see docs/phase0/06 §8) | — |
| Discord presence | Designed | — | Discord app id; probes | — |
| CI/CD | In progress | `validate.yml` and `build.yml` running on GitHub; green on Linux ×2 and Windows ×2 | macOS job waiting for a runner | Game-data check verified locally to reject a `.big` file |
| Packaging | Designed | — | Unsigned/ad-hoc approach (D-009) to document | — |

## Platforms

| Platform | Status | Testers |
|---|---|---|
| Windows x64 | Builds (CI, MSVC + clang-cl) | Project owner |
| Linux x64 / Steam Deck | Builds (CI, GCC + Clang) | None yet |
| macOS arm64 | Not started | None yet |

## Game modes (original content)

| Mode | Boots | Playable | Verified by |
|---|---|---|---|
| World Circuit | — | — | — |
| Single Event (Race / Showoff) | — | — | — |
| Practice / Freeride | — | — | — |
| Time Challenge | — | — | — |
| Two-player split screen | — | — | — |

*(Mode list to be confirmed against the actual game menus during Phase 1.)*

## Open questions blocking progress

See `docs/phase0/README.md` → "Open questions".
