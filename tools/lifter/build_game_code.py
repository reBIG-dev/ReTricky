#!/usr/bin/env python3
"""Builds the game code library (game-code.dll) from the player's own game.

The launcher runs this after it has copied the files from the player's disc,
with the Python and the C compiler that come with a release (see
docs/building/releases.md). Nothing has to be installed first.

    build_game_code.py build --xbe game-data/default.xbe --output <folder>
                             --work <folder> --lifter-dir <folder> --compiler <program>
        Translates the game's executable to C (tools/lifter/lift.py), compiles
        it and puts the library and its version in the output folder. It prints
        lines for the launcher:
            progress <percent> <what it is doing>
            error <what went wrong, for the player>

    build_game_code.py write-list <header>
        Writes the C header with the names of the functions ReTricky supplies
        to the game code, and the version. retricky.exe is built with the same
        header. Needs nothing from the disc.

    build_game_code.py version
        Prints the version. A library with another version does not work with
        this retricky.exe and has to be built again.
"""

import argparse
import hashlib
import importlib.util
import os
import platform
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

import lift

ROOT = lift.REPOSITORY_ROOT

# The sources of the library besides the translated code.
LIBRARY_SOURCES = [
    "game/library/game_code_library.c",
    "game/main/lifted_code_bridge.c",
]
LIBRARY_HEADERS = [
    "game/library/game_code_interface.h",
    "runtime/kernel/include/retricky/kernel/guest_registers.h",
    "runtime/kernel/include/retricky/kernel/lifted_code_hooks.h",
]
LIBRARY_INCLUDE_FOLDERS = ["game/library", "runtime/kernel/include"]

LIST_HEADER_NAME = "replaced_function_list.h"
VERSION_FILE_NAME = "game-code-version.txt"
LIBRARY_NAMES = {"Windows": "game-code.dll", "Darwin": "game-code.dylib"}
LIBRARY_NAME = LIBRARY_NAMES.get(platform.system(), "game-code.so")

COMPILE_OPTIONS = [
    "-std=gnu11", "-O2",
    "-w",  # The translated code is machine-made: its warnings are not ours.
    # The game reads the same memory as different types, and counts on numbers
    # going round at their limits, as the Xbox's processor does.
    "-fno-strict-aliasing", "-fwrapv",
    # Multiply and add as two steps, each rounded, as on the Xbox. Apple's processors
    # have one instruction for both, which gives slightly different numbers.
    "-ffp-contract=off",
]
LINK_OPTIONS = ["-shared"]
if platform.system() == "Windows":
    LINK_OPTIONS += ["-unwindlib=none"]  # That library is for C++.
elif platform.system() == "Darwin":
    COMPILE_OPTIONS += ["-fvisibility=hidden"]
else:
    # The registers are thread-local. This is the quick way to reach them, and
    # they fit in the room Linux keeps for libraries loaded later.
    COMPILE_OPTIONS += ["-fPIC", "-fvisibility=hidden", "-ftls-model=initial-exec"]
    LINK_OPTIONS += ["-lm"]

# Compiling the largest file takes about 550 MB of memory on Windows. The compiler in a
# Linux or Mac release (Zig) needs up to 1200 MB for a file, and about 2100 MB for one.
# What is left free there is enough for that one file, and for the rest of the system.
MEMORY_PER_COMPILER = 700 * 1024 * 1024
MEMORY_LEFT_FREE = 0
if platform.system() != "Windows":
    MEMORY_PER_COMPILER = 1200 * 1024 * 1024
    MEMORY_LEFT_FREE = 1536 * 1024 * 1024

# Where each part starts on the progress bar, in percent, by how long they take.
STEP_PROGRESS = {
    "fetch": (0, "Checking the tools"),
    "parse": (1, "Reading the game's program"),
    "disasm": (2, "Finding the game's code"),
    "classify": (42, "Sorting the game's code"),
    "translate": (43, "Translating the game's code"),
}
COMPILE_START = 66
LINK_START = 98


def report(percent: int, text: str) -> None:
    print(f"progress {percent} {text}", flush=True)


def game_code_version() -> str:
    """A hash of everything that decides what the library is, apart from the disc."""
    digest = hashlib.sha256()
    parts = ["tools/lifter/lift.py", "tools/lifter/build_game_code.py",
             *LIBRARY_SOURCES, *LIBRARY_HEADERS]
    for part in parts:
        # The same on every system, whatever line endings the file has there.
        digest.update((ROOT / part).read_bytes().replace(b"\r\n", b"\n"))
        digest.update(b"\0")
    return digest.hexdigest()[:16]


def write_list(path: Path) -> None:
    names = [f"    X({name})" for name in lift.REPLACED_FUNCTIONS.values()]
    text = ("/* Made by tools/lifter/build_game_code.py from REPLACED_FUNCTIONS in lift.py.\n"
            " * Do not edit. */\n"
            "#pragma once\n\n"
            f'#define RETRICKY_GAME_CODE_VERSION "{game_code_version()}"\n\n'
            "#define RETRICKY_REPLACED_FUNCTIONS(X) \\\n"
            + " \\\n".join(names) + "\n")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(text.encode("utf-8"))


class BundledLift(lift.Lift):
    """The translation, with the Python running this instead of one made for it.

    A release's own Python already has the disassembler."""

    def python(self) -> str:
        return sys.executable

    def lifter_module(self, module: str, *arguments) -> list:
        # -E and -s: whatever Python settings the PC has are not for this. -B: no files
        # beside the scripts, which would break the signature of a Mac app.
        return [self.python(), "-E", "-s", "-B", "-X", "utf8", "-m", f"tools.{module}",
                *[str(argument) for argument in arguments]]

    # The script that packs a release checks the versions of the lifter and the
    # disassembler, and leaves out the parts of the lifter that are not used.

    def fetch_lifter(self) -> None:
        pass  # check_tools has seen that it is there.

    def set_up_python(self) -> None:
        # In a Linux or Mac release it is beside the lifter's tools, which run from there.
        if (importlib.util.find_spec("capstone") is None
                and not (self.lifter_dir / "capstone").is_dir()):
            raise lift.LiftError("The disassembler (capstone) is missing from this copy of "
                                 "ReTricky. Download ReTricky again.")

    def starting(self, step: str) -> None:
        report(*STEP_PROGRESS[step])


def free_memory() -> int:
    """The memory that is free now, in bytes, or 0 if that is not known."""
    if platform.system() == "Windows":
        import ctypes

        class MemoryStatus(ctypes.Structure):
            _fields_ = [("length", ctypes.c_ulong), ("load", ctypes.c_ulong)] + [
                (name, ctypes.c_ulonglong) for name in (
                    "total", "available", "total_page", "available_page", "total_virtual",
                    "available_virtual", "available_extended")]

        status = MemoryStatus()
        status.length = ctypes.sizeof(status)
        if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status)):
            return status.available
        return 0
    # Linux keeps files it has read in memory, and gives that memory up when a program
    # needs it. MemAvailable counts it; the numbers of sysconf below do not.
    memory_file = Path("/proc/meminfo")
    if memory_file.exists():
        for line in memory_file.read_text(encoding="utf-8").splitlines():
            if line.startswith("MemAvailable:"):
                return int(line.split()[1]) * 1024
    try:
        page_size = os.sysconf("SC_PAGE_SIZE")
        if platform.system() == "Darwin":
            # It does not say how much is free. Half of all memory is a safe guess.
            return os.sysconf("SC_PHYS_PAGES") * page_size // 2
        return os.sysconf("SC_AVPHYS_PAGES") * page_size
    except (ValueError, OSError):
        return 0


def compilers_at_once() -> int:
    """How many files to compile at the same time: one for each processor core,
    as far as the memory goes."""
    count = os.cpu_count() or 1
    memory = free_memory()
    if memory > 0:
        count = min(count, (memory - MEMORY_LEFT_FREE) // MEMORY_PER_COMPILER)
    return max(1, count)


def run_tool(command: list, log: Path) -> None:
    """Runs the compiler or the linker. Its output goes to a log file."""
    # The compiler in a Linux or Mac release (Zig) keeps files for its next run. They go
    # beside the log, in the work folder, which is removed at the end.
    cache = str(log.parent / "compiler-cache")
    environment = {**os.environ, "ZIG_GLOBAL_CACHE_DIR": cache, "ZIG_LOCAL_CACHE_DIR": cache}

    # No console window for each of them on Windows.
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    with log.open("wb") as output:
        result = subprocess.run([str(part) for part in command], stdin=subprocess.DEVNULL,
                                stdout=output, stderr=subprocess.STDOUT, creationflags=flags,
                                env=environment)
    if result.returncode != 0:
        raise lift.LiftError(f"The compiler failed (exit code {result.returncode}). See {log}")


def check_tools(compiler: str, lifter_dir: Path) -> None:
    """Fails early, and says so plainly, if a part of the release is gone."""
    parts = {"the compiler": shutil.which(compiler) is not None,
             "the code translator": (lifter_dir / "tools").is_dir()}
    missing = [part for part, there in parts.items() if not there]
    if missing:
        raise lift.LiftError(f"ReTricky's installer folder is incomplete: {' and '.join(missing)} "
                             "cannot be found. Your antivirus may have removed files. "
                             "Download ReTricky again")


def compile_library(compiler: str, translated: Path, work: Path) -> Path:
    """Compiles the translated code and the library's own sources, and links them."""
    write_list(translated / LIST_HEADER_NAME)
    objects = work / "objects"
    shutil.rmtree(objects, ignore_errors=True)
    objects.mkdir(parents=True, exist_ok=True)
    includes = [f"-I{translated}", *[f"-I{ROOT / folder}" for folder in LIBRARY_INCLUDE_FOLDERS]]

    # The largest first, so that none of those is left alone at the end.
    sources = sorted([*translated.glob("*.c"), *[ROOT / source for source in LIBRARY_SOURCES]],
                     key=lambda source: source.stat().st_size, reverse=True)

    total = sum(source.stat().st_size for source in sources)
    done = 0
    report(COMPILE_START, "Building the game")
    with ThreadPoolExecutor(compilers_at_once()) as pool:
        jobs = {pool.submit(run_tool, [compiler, *COMPILE_OPTIONS, *includes, "-c", source,
                                       "-o", objects / f"{source.stem}.o"],
                            work / "logs" / f"{source.stem}.log"): source for source in sources}
        try:
            for job in as_completed(jobs):
                job.result()
                done += jobs[job].stat().st_size
                report(COMPILE_START + (LINK_START - COMPILE_START) * done // total,
                       "Building the game")
        except BaseException:
            pool.shutdown(cancel_futures=True)
            raise

    report(LINK_START, "Putting the game together")
    library = work / LIBRARY_NAME
    run_tool([compiler, *sorted(objects.glob("*.o")), *LINK_OPTIONS, "-o", library],
             work / "logs" / "link.log")
    return library


def build(arguments) -> None:
    started = time.monotonic()
    check_tools(arguments.compiler, arguments.lifter_dir)
    work = arguments.work.resolve()
    version = game_code_version()
    # What another version left behind is of no use.
    work_version = work / VERSION_FILE_NAME
    if work.exists() and (not work_version.exists()
                          or work_version.read_text(encoding="utf-8") != version):
        shutil.rmtree(work)
    (work / "logs").mkdir(parents=True, exist_ok=True)
    work_version.write_text(version, encoding="utf-8")

    translated = work / "translated"
    BundledLift(xbe=arguments.xbe.resolve(), work=work, output=translated,
                lifter_dir=arguments.lifter_dir.resolve()).run_all(force=False)
    library = compile_library(arguments.compiler, translated, work)

    # The version goes last: with it, the library counts as finished.
    output = arguments.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    (output / VERSION_FILE_NAME).unlink(missing_ok=True)
    os.replace(library, output / LIBRARY_NAME)
    (output / VERSION_FILE_NAME).write_text(version + "\n", encoding="utf-8")
    if not arguments.keep_work:
        shutil.rmtree(work, ignore_errors=True)
    print(f"Built {output / LIBRARY_NAME} in {time.monotonic() - started:.0f} s", flush=True)
    report(100, "Done")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    commands = parser.add_subparsers(dest="command", required=True)
    build_command = commands.add_parser("build", help="build the library from the player's game")
    build_command.add_argument("--xbe", type=Path, required=True, help="the game's default.xbe")
    build_command.add_argument("--output", type=Path, required=True,
                               help="where the library goes: the folder of retricky.exe")
    build_command.add_argument("--work", type=Path, required=True,
                               help="folder for everything in between; removed at the end")
    build_command.add_argument("--lifter-dir", type=Path, required=True,
                               help="the pinned lifter (see lift.py)")
    build_command.add_argument("--compiler", required=True, help="clang or gcc")
    build_command.add_argument("--keep-work", action="store_true",
                               help="do not remove the work folder, to look into a problem")

    list_command = commands.add_parser("write-list", help="write the list of functions")
    list_command.add_argument("header", type=Path)
    commands.add_parser("version", help="print the version")
    arguments = parser.parse_args()

    # The launcher reads this as UTF-8 whatever the PC's own encoding is.
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    if arguments.command == "version":
        print(game_code_version())
    elif arguments.command == "write-list":
        write_list(arguments.header)
    else:
        try:
            build(arguments)
        except (lift.LiftError, OSError) as error:
            print(f"error {error}", flush=True)
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
