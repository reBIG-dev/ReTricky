# Architecture decisions

Each decision has a status: **Proposed** (not settled yet), **Approved**, **Superseded**.
Any third-party code must have its licence and obligations listed here before it is used.

---

## D-001 Recompiler: build our own or depend on xboxrecomp — Approved (2026-12-14), spike passed

**Problem.** SSX Tricky's Xbox executable (`default.xbe`) is 32-bit x86 code. To run natively on modern PCs it must be translated into portable source (static recompilation) and linked against a runtime that replaces the Xbox kernel, GPU and audio hardware.

**Options.**

| | A. Depend on xboxrecomp (pinned, unmodified, as a tool) | B. Write ReTricky's own lifter and runtime |
|---|---|---|
| What it is | sp00nznet/xboxrecomp: Python x86→C lifter plus C runtime libraries (kernel HLE, D3D8 layer, DirectSound, APU) | Our own XBE parser, x86 decoder, lifter and runtime |
| Licence | MIT; `src/apu/` and `nv2a_regs.h` are LGPL-2.1-or-later (from xemu) | Ours |
| Obligations | Keep MIT notice. For LGPL parts: ship their source or a link, allow relinking, keep them as a separate library | None |
| Time to first boot | Months | Likely a year or more of work before the first frame |
| Independence | The lifter and runtime are not ours; the game layer, renderer backend, launcher and modding are | Fully ours |
| Risk | Its D3D8 layer targets D3D11 / OpenGL 3.3, not our SDL_GPU plan; it is a young project (v0.17, Nov 2026). Unknown whether lifted code assumes host pointers (matters for 64-bit / ARM macOS) | Very large scope; we would re-solve problems already solved |

**Recommendation: a hybrid.** Use xboxrecomp's **lifter only** (as a pinned, unmodified external tool, invoked by `rtinstall`), and write ReTricky's **own runtime** (kernel layer, Direct3D 8 translation, renderer, audio, input, VFS).

The runtime is where nearly all of ReTricky's features, platform support and mod hooks live, so owning it is what makes ReTricky independent. Keep the lifter behind a `tools/lifter` interface so it can be replaced with our own later without touching the runtime.

**The hybrid was chosen on 2026-12-14, subject to a feasibility test. Must be verified in the spike:**
1. Does the lifter's output depend on its runtime's ABI, or can it target ours? (Read its output format; do not copy its runtime.)
2. Does the output use 32-bit guest addresses into a memory arena (portable) or host pointers (Windows x86-only)?
3. Can it lift SSX Tricky's XBE to compilable C at all?

OpenTricky is GPL-3.0. Its code is not used in either option.

---

## D-002 No game content in the repository or releases — Approved (2026-12-14)

Nothing from the original disc ships: not code (original or recompiled), not art, audio, video, models, text or quotes. CI never has access to a disc image. Builds that contain recompiled game code are produced on the user's machine and must not be shared.

The launcher's character art and quotes are loaded at runtime from the user's extracted game data or from user-supplied files.

Consequence: the game executable is built at install time on the user's machine. See D-003.

---

## D-003 Install-time build with a bundled toolchain — Approved (2026-12-14), option A

Because the recompiled game cannot be distributed (D-002), the user's machine must compile it. Options:

* **A (recommended): bundle a pinned, portable C compiler** with the launcher (candidates: an LLVM/clang distribution, or `zig cc`, which is a single portable download on all three platforms). The user needs no developer tools. Download size grows (estimate 50–150 MB, unverified).
* B: require the user to install a compiler (MSYS2 / Xcode tools / gcc), as OpenTricky does. Simpler for us, harder for players.

Spike: ~895k lines of C; -O0 full build 58 s on 4 cores; -O2 needs ~1 GB RAM per parallel job. Clang / zig cc not yet measured.

---

## D-004 SDL3 for platform, input, audio and GPU — Approved (2026-12-14)

SDL3 (zlib licence). SDL_GPU gives D3D12 on Windows, Vulkan on Linux and Metal on macOS from one renderer. Shaders for translated Xbox fixed-function and register-combiner state are generated at runtime and compiled per backend (SDL_shadercross, zlib, or our own SPIR-V path; to be decided in Phase 3).

Alternative considered: separate D3D11 / Vulkan / Metal backends. Rejected for now: three times the renderer work for a single maintainer.

---

## D-005 Launcher UI: RmlUi on SDL3 — Approved (2026-12-14)

Settled on 2026-12-14: the repo ships only ReTricky's own art; character art, background and quotes load at runtime from the theme folder or extracted disc.

RmlUi (MIT) renders HTML/CSS-like documents. The SSX-style look lives in our own `.rml` / `.rcss` files and art, so it can be changed without recompiling.

Alternatives considered: Dear ImGui (hard to make look like the mockups), Qt (large, LGPL obligations), Avalonia/.NET or Tauri/web (adds a second language and runtime).
Note: OpenTricky's launcher also uses RmlUi. Using the same library does not make the launchers alike; layout, art, code and behaviour are all ours.

---

## D-006 Discord presence lives in the launcher — Approved (2026-12-14)

The game reports state over GameLink; the launcher talks to Discord. Keeps networking and third-party code out of the game process.

---

## D-007 Settings and manifests in TOML; IPC and load plan in JSON — Approved (2026-12-14)

Humans edit settings and mod manifests, so TOML (comments, readable). Machines exchange IPC messages and load plans, so JSON.

---

## D-008 ReTricky licence: GPL-3.0-or-later — Approved (2026-12-14)

**Choice:** GPL-3.0-or-later for all of ReTricky's own code. Documentation CC-BY-4.0. Mod package schemas (manifest, load plan, GameLink protocol) MIT, so other tools can implement them freely.

**Why:**
1. **Keeps ReTricky open.** Anyone may fork it, but forks that ship must share their source. For a community project meant to last, this stops a closed rebrand of our work.
2. **Compatible with everything planned:** xboxrecomp (MIT), xemu-derived parts (LGPL-2.1-or-later), SDL3 (zlib), RmlUi (MIT), toml++ (MIT), dr_libs / stb_vorbis (public domain / MIT), Slopesmith schemas (Apache-2.0, one-way compatible with GPLv3).
3. **Matches the ecosystem.** OpenTricky and Snowknife are GPL-3.0. SlawSimulation's own OpenTricky contributions are already GPL there, so there is never any doubt if ideas or those lines move across.
4. **"or-later"** lets the project adopt a future GPL version without contacting every contributor. GPL-3.0-or-later code combines with GPL-3.0-only code (the result is GPL-3.0).

**Trade-off:** companies can't put ReTricky code in closed products. MIT would allow that, but gives no protection against a closed fork.

Note: the licence covers our code only. Built game executables contain translated game code and must never be distributed under any licence.

---

## D-009 No paid code signing — Approved (2026-12-14)

ReTricky will not pay for an Apple Developer account or a Windows certificate.

* **Windows:** releases are unsigned. Users see SmartScreen ("More info → Run anyway"). Mitigations: zip releases, published SHA-256 checksums, free GitHub artifact attestations (Sigstore). Free option to evaluate later: SignPath Foundation's code signing for open-source projects (application required; no cost) **[eligibility unverified]**.
* **macOS:** apps are ad-hoc signed (free; required on Apple Silicon) but not notarised. Users approve the first launch in System Settings → Privacy & Security → "Open Anyway". The game executable built locally on the user's Mac is not quarantined, so it does not hit this prompt **[to verify on current macOS]**. Documented step by step in the macOS install guide.
* **Linux:** no signing needed; checksums and attestations as for Windows.

---

## D-010 Read the existing OpenTricky mod formats — Approved (2026-12-14)

ReTricky's mod core reads, through its own code, the package formats from SlawSimulation's OpenTricky branches (`texture.json` packageFormat 1/2, Slopesmith map folders, music packs), so existing mods work without repackaging. A `retricky-mod.toml` manifest is optional for these "legacy" packages: missing metadata is derived from their own JSON.

---

## D-011 FreeType for the launcher's text — Approved (2026-12-21)

RmlUi draws text through FreeType. FreeType is offered under two licences; ReTricky uses the FreeType Licence (FTL), a BSD-style licence that asks for a credit in the documentation and works with GPL-3.0-or-later. Like SDL3, it is downloaded and built with the launcher, never kept in the repository. No font is shipped: the launcher uses fonts that come with the computer, or ones the player puts in their theme folder.

---

## D-012 The compiler and Python that come with a release — Approved (2026-12-24)

D-003 said a C compiler comes with the launcher, but not which one. The translator is written in Python, so a release needs that as well.

| | Clang from llvm-mingw 20261215 | Zig cc |
|---|---|---|
| Part of the zip | about 53 MB, only the files that are used | about 100 MB |
| Licence | Apache-2.0 with LLVM exception; the Windows headers and libraries of mingw-w64 are public domain and similar | MIT, and the same for the parts it includes |

Chosen: Clang from llvm-mingw, with Python 3.14.11 (PSF licence) from Python's own NuGet package and the Capstone 5.0.9 package D-001 already uses. All are official downloads, pinned by SHA-256 in `tools/release/pack_release.py`. The whole zip is about 70 MB.

The translated code is built as a library of its own, so the `retricky.exe` in a release never changes on the player's PC and holds nothing from the disc. See docs/building/releases.md.

## D-013 The compiler that comes with the Linux release — Approved (2026-12-27)

Linux needs a compiler of its own in the zip: many systems, such as the Steam Deck, have none.

| | Zig 0.17.1 | Clang from LLVM |
|---|---|---|
| Part of the zip | about 75 MB, only the files that are used | more, with the system's headers and libraries added |
| Works on | every 64-bit Linux: one program that needs nothing else | needs libraries that differ between systems |
| Licence | MIT; the parts of Clang, LLVM and glibc in it: Apache-2.0 with LLVM exception, LGPL-2.1 and similar | Apache-2.0 with LLVM exception; glibc LGPL-2.1 |

Chosen: Zig, from its official package on PyPI, pinned by SHA-256 in `tools/release/pack_release.py`. Python is not packed, because Linux systems have it.

## D-014 The compiler and Python that come with the Mac release — Approved (2026-12-27)

Macs have neither a compiler nor Python until the player installs Apple's developer tools, so both are packed. They are the ones already approved for the other systems, in their official builds for Macs:

| | From | Licence |
|---|---|---|
| Zig 0.17.1, as in D-013, for Apple silicon and Intel | its packages on PyPI | MIT; the parts of Clang and LLVM in it: Apache-2.0 with LLVM exception; Apple's system headers in it: APSL-2.0 |
| Python 3.14.11, as in D-012 | the installer for macOS on python.org, of which only the needed files are taken | PSF licence |
| Capstone 5.0.9, as in D-001 | its package on PyPI | BSD-3-Clause |

All are pinned by SHA-256 in `tools/release/mac_app.py`. The app is signed ad hoc, as D-009 says.
