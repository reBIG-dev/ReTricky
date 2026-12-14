# ReTricky — Project status

Last updated: 2026-12-14 · Phase: **0.5 done (feasibility spike passed); Phase 1 approved, starting**

Status values: **Not started** · **Designed** (documented, not built) · **In progress** · **Works** (with evidence) · **Tested** (evidence + where/who).
"Builds on CI" is never listed as "Works".

## Summary

No ReTricky code exists yet and no repository has been created. Phase 0 documents are written. The feasibility spike (docs/phase0/11) showed the USA disc's XBE can be fully translated to C that compiles.

## Subsystems

| Subsystem | Status | What works | What's incomplete | Tested on |
|---|---|---|---|---|
| Architecture & decisions | Designed | All decisions D-001–D-010 approved | — | — |
| Repository & build system | In progress | Initial commit prepared | Private GitHub repo ReTricky to be created | — |
| ISO verification & extraction | Designed (spike prototype) | Throwaway reader extracted `default.xbe` and listed all 254 files from the owner's disc | Production code; full-ISO hash | Owner's disc, Linux VM, 2026-12-14 |
| XBE parser | Designed (spike prototype) | Sections, entry, 114 kernel imports, XDK versions read | Production code | Owner's disc, 2026-12-14 |
| Lifter (x86 → C) | Spike passed | xboxrecomp v0.19.0 translated 6,689/6,689 functions; output compiles (gcc, x86_64, -O0) | Integration into rtinstall; clang/zig/MSVC; ARM | Owner's PC (Linux VM), 2026-12-14 |
| Install-time toolchain | Designed | Build cost measured with gcc | Choose clang vs zig cc; bundle | — |
| Runtime: core / memory | Designed | — | — | — |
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
| CI/CD | Designed | — | — | — |
| Packaging | Designed | — | Unsigned/ad-hoc approach (D-009) to document | — |

## Platforms

| Platform | Status | Testers |
|---|---|---|
| Windows x64 | Not started | Project owner |
| Linux x64 / Steam Deck | Not started | None yet |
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
