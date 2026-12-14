# Building ReTricky

This builds ReTricky's own code (the runtime libraries and their tests). Building the
game itself from a disc image comes later in Phase 1 (milestones 1.2 and 1.3).

## What you need

| | Windows | Linux | macOS |
|---|---|---|---|
| Compiler | Visual Studio 2022 or newer, "Desktop development with C++" (add "C++ Clang tools" for the clang preset) | GCC 12+ or Clang 15+ | Xcode command line tools |
| CMake | 3.24 or newer (included with Visual Studio) | 3.24 or newer | 3.24 or newer |
| Ninja | Included with Visual Studio | `ninja-build` package | `brew install ninja` |
| Python | 3.10+ (for the CI checks) | 3.10+ | 3.10+ |

## Build and test

Open a terminal in the ReTricky folder. On Windows, use **Developer PowerShell for VS**
so the compiler is found.

| Platform | Configure | Build | Test |
|---|---|---|---|
| Windows (MSVC) | `cmake --preset windows-msvc` | `cmake --build --preset windows-msvc` | `ctest --preset windows-msvc` |
| Windows (clang-cl) | `cmake --preset windows-clang` | `cmake --build --preset windows-clang` | `ctest --preset windows-clang` |
| Linux (GCC) | `cmake --preset linux-gcc` | `cmake --build --preset linux-gcc` | `ctest --preset linux-gcc` |
| Linux (Clang) | `cmake --preset linux-clang` | `cmake --build --preset linux-clang` | `ctest --preset linux-clang` |
| macOS | `cmake --preset macos` | `cmake --build --preset macos` | `ctest --preset macos` |

Build output goes to `build/<preset>/`, which Git ignores.

**windows-clang:** use the clang-cl that comes with Visual Studio (the "C++ Clang tools"
component). A separately installed LLVM is often older than Visual Studio's C++ library
accepts, which fails with `error STL1000: Unexpected compiler version`. In a Developer
PowerShell, `where.exe clang-cl` should list the Visual Studio copy
(`...\VC\Tools\Llvm\x64\bin\clang-cl.exe`) first.

Presets build in Debug. For a Release build add `-DCMAKE_BUILD_TYPE=Release` to the
configure command.

## Build options

| Option | Default | Meaning |
|---|---|---|
| `RETRICKY_BUILD_TESTS` | `ON` | Build the unit tests |
| `RETRICKY_WARNINGS_AS_ERRORS` | `OFF` | Fail the build on any compiler warning. CI turns this on |

## Before you push

```
python tools/ci/check_no_game_data.py
clang-format --dry-run --Werror <changed .cpp/.h files>
```

CI runs both, plus the build and tests on Windows, Linux and macOS (see `.github/workflows/`).
