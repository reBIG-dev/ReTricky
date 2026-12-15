# ReTricky — Project status

Last updated: 2026-12-14 · Phase: **1 — milestones 1.1–1.3 done; milestone 1.4 (runtime skeleton) part 2 ready for review**

Status values: **Not started** · **Designed** (documented, not built) · **In progress** · **Works** (with evidence) · **Tested** (evidence + where/who).
"Builds on CI" is never listed as "Works".

## Summary

The game's code is translated from the user's own disc, compiled, and linked with ReTricky's runtime into a `retricky` executable. It starts the game, which creates its threads, allocates memory, sets up timers and reads the console settings, until the first kernel function ReTricky does not implement yet (currently NtOpenFile: the game opening its first file, which needs the virtual file system), where it stops with a clear message and a crash report. Nothing is drawn yet.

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
| Runtime: kernel | In progress (1.4) | `retricky_kernel`: XBE loading, all 114 imports connected; 66 of 105 kernel functions implemented: threads (one game thread runs at a time, as on the Xbox's single CPU, with 2 ms time slices), thread-local storage, events, waits with timeouts, critical sections, handles, virtual/contiguous memory and pool, timers and DPCs, clocks and dates, console settings (USA, English). Unimplemented ones stop with the function's name and arguments | Files (part 3), graphics/audio/interrupt functions, SHA-1, NtPulseEvent | Unit tests (local, GCC/Clang). Real game, Linux VM, 2026-12-14: creates its main thread and runs its start-up code up to its first file open (NtOpenFile) |
| Runtime: VFS | Designed | — | — | — |
| Runtime: graphics | Designed | — | XDK version, shader approach | — |
| Runtime: audio | Designed | — | Music format, voice routing unknown | — |
| Runtime: input | Designed | — | — | — |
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
