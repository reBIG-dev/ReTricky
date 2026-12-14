# Third-party components

Every dependency is listed here with its licence and obligations before it is used (see docs/decisions.md).

| Component | Used for | Licence | Obligations | Status |
|---|---|---|---|---|
| xboxrecomp (sp00nznet) | x86 → C lifter, run as a pinned external tool at install time | MIT (some runtime files LGPL-2.1-or-later; we do not use its runtime) | Keep copyright and licence notice | Approved (D-001) |
| Capstone | Disassembler used by the lifter | BSD-3-Clause | Keep notice | Approved with D-001 |
| SDL3 | Window, input, audio, GPU | zlib | None beyond notice in docs | Approved (D-004) |
| RmlUi | Launcher UI | MIT | Keep notice | Approved (D-005) |
| toml++ | Settings and manifests | MIT | Keep notice | Approved (D-007) |
| JSON library | IPC and load plan | to be chosen | — | Pending choice |
| Bundled C compiler (clang or zig cc) | Install-time game build | Apache-2.0 with LLVM exception / MIT | Keep notices; ship licence files | Approved (D-003), candidate to be chosen |
