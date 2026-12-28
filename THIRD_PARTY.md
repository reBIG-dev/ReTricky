# Third-party components

Every dependency is listed here with its licence and obligations before it is used (see docs/decisions.md).

## At a glance

| Component | Licence | Status |
|---|---|---|
| [xboxrecomp](#xboxrecomp) | MIT | Approved (D-001) |
| [Capstone](#capstone) | BSD-3-Clause | Approved with D-001 |
| [SDL3](#sdl3) | zlib | Approved (D-004), in use |
| [RmlUi](#rmlui) | MIT | Approved (D-005), in use |
| [FreeType](#freetype) | FreeType Licence | Approved (D-011), in use |
| [toml++](#toml) | MIT | Approved (D-007) |
| [JSON library](#json-library) | to be chosen | Pending choice |
| [llvm-mingw](#llvm-mingw) | Apache-2.0 with LLVM exception | Approved (D-012) |
| [Zig](#zig) | MIT | Approved (D-013, D-014) |
| [Python](#python) | PSF licence | Approved (D-012, D-014) |
| [SMAA](#smaa) | MIT | Approved 2026-12-21, in use |
| [Controller and key prompts](#controller-and-key-prompts) | CC0 1.0 | Chosen 2026-12-24, in use |
| [Liberation Sans Bold](#liberation-sans-bold) | SIL Open Font License 1.1 | In use since 2026-12-25 |

## xboxrecomp

xboxrecomp (sp00nznet) v0.19.0, commit e71693b.

- **Used for:** x86 → C lifter, downloaded and hash-checked by tools/lifter/lift.py at install time. It is not part of the repository.
- **Licence:** MIT (some runtime files LGPL-2.1-or-later; we do not use its runtime).
- **Obligations:** Keep copyright and licence notice.
- **Status:** Approved (D-001).

## Capstone

Capstone 5.0.9 (Python package).

- **Used for:** Disassembler used by the lifter; installed by lift.py into a private Python environment.
- **Licence:** BSD-3-Clause.
- **Obligations:** Keep notice.
- **Status:** Approved with D-001.

## SDL3

SDL3 3.4.22.

- **Used for:** Window, input, audio, GPU. Downloaded from SDL's official release and hash-checked by cmake/Sdl3.cmake when the game is built, then changed by three scripts in the cmake folder: KeepPicturesOnTheCard, ReuseSamplers and ExactShaderMaths (marked in the source, as the licence asks). It is not part of the repository.
- **Licence:** zlib.
- **Obligations:** None beyond notice in docs.
- **Status:** Approved (D-004), in use.

## RmlUi

RmlUi 6.3, commit ba95ffe.

- **Used for:** Launcher screens. Downloaded from its Git repository at that commit by cmake/RmlUi.cmake when the launcher is built. It is not part of the repository.
- **Licence:** MIT.
- **Obligations:** Keep notice: build-game.bat copies it into dist\licences.
- **Status:** Approved (D-005), in use.

## FreeType

FreeType 2.13.3.

- **Used for:** Text for the launcher (RmlUi draws its letters with it). Downloaded from FreeType's official release and hash-checked by cmake/RmlUi.cmake. It is not part of the repository.
- **Licence:** FreeType Licence (FTL; FreeType is also offered under GPL-2.0, we use the FTL).
- **Obligations:** Credit in the documentation (docs/launcher.md) and the licence copied into dist\licences.
- **Status:** Approved (D-011), in use.

## toml++

- **Used for:** Settings and manifests.
- **Licence:** MIT.
- **Obligations:** Keep notice.
- **Status:** Approved (D-007).

## JSON library

- **Used for:** IPC and load plan.
- **Licence:** to be chosen.
- **Status:** Pending choice.

## llvm-mingw

llvm-mingw 20261215 (Clang, LLD, mingw-w64 headers and libraries).

- **Used for:** The C compiler in a release, which builds the game's code on the player's PC. Official download, hash-checked by tools/release/pack_release.py. It is not part of the repository.
- **Licence:** Apache-2.0 with LLVM exception; mingw-w64: public domain, ZPL and similar.
- **Obligations:** Keep notices: its licence files are copied into the release's licences folder.
- **Status:** Approved (D-012).

## Zig

Zig 0.17.1 (with Clang, LLVM and the headers of glibc, Linux and macOS).

- **Used for:** The C compiler in the Linux and Mac releases, which builds the game's code on the player's computer. Official packages from PyPI, hash-checked by tools/release/pack_release.py. It is not part of the repository.
- **Licence:** MIT; Clang and LLVM: Apache-2.0 with LLVM exception; glibc: LGPL-2.1-or-later; Apple's headers: APSL-2.0.
- **Obligations:** Keep notices: its licence files are copied into the release's licences folder.
- **Status:** Approved (D-013, D-014).

## Python

Python 3.14.11.

- **Used for:** Runs the lifter on the player's PC. Python's own NuGet package on Windows and its own installer on Macs, hash-checked the same way. It is not part of the repository.
- **Licence:** PSF licence.
- **Obligations:** Keep licence: copied into the release's licences folder.
- **Status:** Approved (D-012, D-014).

## SMAA

SMAA (iryoku/smaa), commit 71c806a.

- **Used for:** Smooth edges setting: SMAA.hlsl and its two lookup pictures, kept in third_party/smaa.
- **Licence:** MIT.
- **Obligations:** Keep notice: third_party/smaa/LICENSE.txt, copied into dist\licences by build-game.bat.
- **Status:** Approved 2026-12-21, in use.

## Controller and key prompts

Controller and key prompts by Nicolae "Xelu" Berbece, from consolemods.org and, for the Switch, from the artist's own page, thoseawesomeguys.com/prompts.

- **Used for:** Button pictures of the Xbox Alt, Xbox 360, Switch and GC Alt profiles: assets/icons/xboxOG_alt, xbox360, switch and gamecubeALT (except the pictures of whole controllers, and gamecubeALT's left_shoulder.png and select.png, which were drawn for ReTricky).
- **Licence:** CC0 1.0. The page of every file used was read on 2026-12-24 (consolemods.org/wiki/File:ButtonIcon-Xbox-A.png and so on); all say "Released under Creative Commons 0 (CC0) license". The artist's page and the readme in the pack say the same.
- **Obligations:** None; credited here.
- **Status:** Chosen 2026-12-24, in use.

## Liberation Sans Bold

Liberation Sans Bold, from https://github.com/liberationfonts/liberation-fonts.

- **Used for:** The letters on the PS2's shoulder and stick buttons (L1, R1, L2, R2, L3 and R3 in assets/icons/ps2) and on the GameCube's (assets/icons/gamecubeOG and the controller in gamecubeALT) use its outlines, which are in tools/controller_icons/draw_ps2_buttons.py and picture_files.py. The font itself is not part of the repository.
- **Licence:** SIL Open Font License 1.1.
- **Obligations:** Credited here.
- **Status:** In use since 2026-12-25.
