# Third-party components

Every dependency is listed here with its licence and obligations before it is used (see docs/decisions.md).

| Component | Used for | Licence | Obligations | Status |
|---|---|---|---|---|
| xboxrecomp (sp00nznet) v0.19.0, commit e71693b | x86 → C lifter, downloaded and hash-checked by tools/lifter/lift.py at install time; not part of the repository | MIT (some runtime files LGPL-2.1-or-later; we do not use its runtime) | Keep copyright and licence notice | Approved (D-001) |
| Capstone 5.0.9 (Python package) | Disassembler used by the lifter; installed by lift.py into a private Python environment | BSD-3-Clause | Keep notice | Approved with D-001 |
| SDL3 3.4.22 | Window, input, audio, GPU. Downloaded from SDL's official release and hash-checked by cmake/Sdl3.cmake when the game is built; not part of the repository | zlib | None beyond notice in docs | Approved (D-004), in use |
| RmlUi | Launcher UI | MIT | Keep notice | Approved (D-005) |
| toml++ | Settings and manifests | MIT | Keep notice | Approved (D-007) |
| JSON library | IPC and load plan | to be chosen | — | Pending choice |
| Bundled C compiler (clang or zig cc) | Install-time game build | Apache-2.0 with LLVM exception / MIT | Keep notices; ship licence files | Approved (D-003), candidate to be chosen |
