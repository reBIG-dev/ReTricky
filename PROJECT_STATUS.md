# ReTricky — Project status

Last updated: 2026-12-14 · Phase: **1 — milestone 1.1 (repository and build skeleton) ready for review**

Status values: **Not started** · **Designed** (documented, not built) · **In progress** · **Works** (with evidence) · **Tested** (evidence + where/who).
"Builds on CI" is never listed as "Works".

## Summary

No ReTricky code exists yet and no repository has been created. Phase 0 documents are written. The feasibility spike (docs/phase0/11) showed the USA disc's XBE can be fully translated to C that compiles.

## Subsystems

| Subsystem | Status | What works | What's incomplete | Tested on |
|---|---|---|---|---|
| Architecture & decisions | Designed | All decisions D-001–D-010 approved | — | — |
| Repository & build system | In progress (1.1) | Private repo created; CMake build with presets for Windows (MSVC, clang-cl), Linux (GCC, Clang) and macOS; warnings-as-errors option; style config; CI workflows written | macOS build not yet run (waiting for a GitHub runner) | GitHub CI 2026-12-14: Linux GCC, Linux Clang, Windows MSVC, Windows clang-cl build + unit tests pass |
| ISO verification & extraction | Designed (spike prototype) | Throwaway reader extracted `default.xbe` and listed all 254 files from the owner's disc | Production code; full-ISO hash | Owner's disc, Linux VM, 2026-12-14 |
| XBE parser | Designed (spike prototype) | Sections, entry, 114 kernel imports, XDK versions read | Production code | Owner's disc, 2026-12-14 |
| Lifter (x86 → C) | Spike passed | xboxrecomp v0.19.0 translated 6,689/6,689 functions; output compiles (gcc, x86_64, -O0) | Integration into rtinstall; clang/zig/MSVC; ARM | Owner's PC (Linux VM), 2026-12-14 |
| Install-time toolchain | Designed | Build cost measured with gcc | Choose clang vs zig cc; bundle | — |
| Runtime: core / memory | In progress | `retricky_core`: version, platform, architecture and compiler info, with unit tests | Guest memory, logging, timing | Linux GCC/Clang unit tests pass (local, 2026-12-14) |
| Runtime: kernel | Designed | — | Imported-function list unknown | — |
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
