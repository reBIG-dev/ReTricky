# ReTricky — Project status

Last updated: 2026-12-14 · Phase: **1 — milestone 1.1 done; milestone 1.3 (XBE parser, lifting and compiling) ready for review**

Status values: **Not started** · **Designed** (documented, not built) · **In progress** · **Works** (with evidence) · **Tested** (evidence + where/who).
"Builds on CI" is never listed as "Works".

## Summary

No ReTricky code exists yet and no repository has been created. Phase 0 documents are written. The feasibility spike (docs/phase0/11) showed the USA disc's XBE can be fully translated to C that compiles.

## Subsystems

| Subsystem | Status | What works | What's incomplete | Tested on |
|---|---|---|---|---|
| Architecture & decisions | Designed | All decisions D-001–D-010 approved | — | — |
| Repository & build system | In progress (1.1) | Private repo created; CMake build with presets for Windows (MSVC, clang-cl), Linux (GCC, Clang) and macOS; warnings-as-errors option; style config; CI workflows written | macOS build not yet run (waiting for a GitHub runner) | GitHub CI 2026-12-14: Linux GCC, Linux Clang, Windows MSVC, Windows clang-cl build + unit tests pass |
| ISO verification & extraction | In progress (1.2) | `retricky_iso` library + `rtinstall` tool: finds the game partition (XISO and Redump layouts), lists files, identifies the USA disc by `default.xbe` SHA-256, rejects other images with a clear message, extracts with a `manifest.sha256`, verifies extracted files | Full extraction of the real disc not yet run; launcher integration (Phase 2) | Unit tests on synthetic discs (GCC, Clang, ASan/UBSan, local). Real disc on Linux: identify OK, 254 files / 3,011,598,392 bytes listed, PS2 image rejected (2026-12-14) |
| XBE parser | In progress (1.3) | `retricky_xbe` library + `rtinstall xbe`: certificate, sections, library versions, retail/debug entry point, kernel imports | Nothing known missing for 1.3 | Unit tests on synthetic XBEs (GCC, Clang, ASan/UBSan, local). Real disc: title 45410004, 11 sections, 7 libraries, 114 kernel imports, entry 0x154218, matching the spike (2026-12-14) |
| Lifter (x86 → C) | In progress (1.3) | `tools/lifter/lift.py`: pinned xboxrecomp v0.19.0 (hash-checked), private Python env with capstone 5.0.9, resumable steps, `lift.json` with versions and output hashes. `RETRICKY_BUILD_GAME` CMake option compiles the output into a library | clang-cl not yet tried; ARM; bundled compiler (D-003) | Real disc, Linux VM, 2026-12-14: full run ~3.5 min, resume after interruption works, two runs give identical analysis and identical C output; all 8 generated files compile with gcc -O0 (about 1 min on 4 cores). Owner's Windows PC, 2026-12-14: lift.py + RETRICKY_BUILD_GAME build with MSVC (Build Tools 2026) succeeds; output identical to the Linux run |
| Install-time toolchain | Designed | Build cost measured with gcc | Choose clang vs zig cc; bundle | — |
| Runtime: core / memory | In progress | `retricky_core`: build info and SHA-256 (NIST test vectors), with unit tests | Guest memory, logging, timing | Linux GCC/Clang unit tests pass (local, 2026-12-14) |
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
