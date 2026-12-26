#!/usr/bin/env python3
"""Packs a ReTricky release: the zip a player downloads, unpacks and starts.

pack-release.bat builds the programs and then runs this. By hand:

    cmake --preset windows-release
    cmake --build --preset windows-release
    python tools/release/pack_release.py --build build/windows-release

The zip holds the launcher, the game without any code from the disc, and an
"installer" folder with everything that is needed to build the rest of the game
from the player's own disc image: ReTricky's scripts, the lifter, a small Python
and a small C compiler. See docs/building/releases.md.

Python and the compiler are official downloads, pinned by their SHA-256 below.
Only the parts the installer uses are packed. Before the zip is written, every
file in it is checked: nothing may come from the game disc.
"""

import argparse
import fnmatch
import hashlib
import re
import shutil
import subprocess
import sys
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "lifter"))
sys.path.insert(0, str(ROOT / "tools" / "ci"))
import build_game_code  # noqa: E402
import lift  # noqa: E402
from check_no_game_data import FORBIDDEN_EXTENSIONS  # noqa: E402

# The downloads. Changing one of these is a decision to record in
# docs/decisions.md and THIRD_PARTY.md.
COMPILER_FOLDER = "llvm-mingw-20261215-ucrt-x86_64"
COMPILER_URL = ("https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/"
                f"{COMPILER_FOLDER}.zip")
COMPILER_SHA256 = "3a8a99a53ba23f48e8f9c41214e3170a97aeb1b0b7d9dd2eb4e2c514669a2797"
PYTHON_URL = "https://api.nuget.org/v3-flatcontainer/python/3.14.11/python.3.14.11.nupkg"
PYTHON_SHA256 = "8a4fa1ea5416120d30b6488ac4757cd0ccca3f132e3b7da22d696ccad30090ae"
CAPSTONE_URL = ("https://files.pythonhosted.org/packages/50/e6/"
                "6f06fdb6a9ed32b2f7cd9c036b92d5324112c3ef7080f2c71efc367d40dd/"
                "capstone-5.0.9-py3-none-win_amd64.whl")
CAPSTONE_SHA256 = "732cedbbb56d42e723f14d7af6387f1454194a820b4b96b56d1e53f865ef85d0"

# What the installer uses of the compiler: C for 64-bit Windows, and no more.
COMPILER_FILES = [
    "bin/clang-[0-9]*.exe",  # Becomes clang.exe; the one with that name only starts this one.
    "bin/ld.lld.exe",
    "bin/libLLVM-*.dll", "bin/libclang-cpp.dll", "bin/libc++.dll", "bin/libunwind.dll",
    "bin/libwinpthread-1.dll",
    "bin/x86_64-w64-windows-gnu.cfg", "bin/mingw32-common.cfg",
    "lib/clang/*/lib/windows/libclang_rt.builtins-x86_64.a",
    *[f"lib/clang/*/include/{name}" for name in (
        "std*.h", "__std*.h", "float.h", "limits.h", "vadefs.h",
        "mm_malloc.h", "mmintrin.h", "xmmintrin.h", "emmintrin.h")],
    *[f"include/{name}" for name in (
        "_mingw*.h", "corecrt*.h", "float.h", "limits.h", "malloc.h", "math.h", "setjmp.h",
        "std*.h", "string.h", "vadefs.h")],
    *[f"x86_64-w64-mingw32/lib/{name}" for name in (
        "dllcrt2.o", "crtbegin.o", "crtend.o", "libmingw32.a", "libmingwex.a", "libmoldname.a",
        "libmsvcrt.a", "libkernel32.a", "libuser32.a", "libadvapi32.a", "libshell32.a")],
]

# What it does not use of Python.
PYTHON_LEFT_OUT = [
    "DLLs/_asyncio.pyd", "DLLs/_overlapped.pyd", "DLLs/_sqlite3.pyd", "DLLs/sqlite3.dll",
    "DLLs/_ssl.pyd", "DLLs/libssl*", "DLLs/libcrypto*", "DLLs/_zoneinfo.pyd",
    "DLLs/pyexpat.pyd", "DLLs/python.cat",
    *[f"Lib/{name}/*" for name in (
        "_pyrepl", "asyncio", "curses", "dbm", "ensurepip", "idlelib", "pydoc_data",
        "site-packages", "sqlite3", "tkinter", "turtledemo", "unittest", "venv", "wsgiref",
        "xmlrpc")],
    "include/*", "libs/*", "Scripts/*", "Tools/*", "pythonw.exe",
]

# What it uses of the lifter: one folder of its tools for each step in lift.py.
LIFTER_TOOLS = ["__init__.py", "xbe_parser/*", "disasm/*", "func_id/*", "recomp/*"]

README = """ReTricky

1. Start retricky-launcher.exe.
2. Press Insert Disk and choose the image (.iso) of your own SSX Tricky disc
   (Xbox, USA).
3. Wait until it is installed. The files are copied from the image and the game
   is built from them on your PC, which takes a few minutes, once. You need
   about 4 GB of free space.
4. Press Start Game.

Unpack the whole zip into a folder of your own first, not into Program Files.
Saves and settings go into the user-data folder, logs into logs.

When a new version is out, the launcher says so. Press Update to install it:
your saves, settings and installed game stay as they are.

Don't share the folder once the game is installed: game-data and
game-code.dll are made from your own disc. Share the zip instead.

ReTricky is free software under the GPL, version 3 or later (licences folder).
"""


class PackError(Exception):
    """Packing stopped. The message says why."""


def download(url: str, sha256: str, folder: Path) -> Path:
    """Downloads a file, unless an earlier run already did, and checks its hash."""
    path = folder / url.rsplit("/", 1)[1]
    if not path.exists():
        print(f"Downloading {path.name}...", flush=True)
        folder.mkdir(parents=True, exist_ok=True)
        unfinished = path.with_name(path.name + ".part")
        with urllib.request.urlopen(url) as source, unfinished.open("wb") as target:
            shutil.copyfileobj(source, target)
        unfinished.replace(path)
    actual = lift.file_hash(path)
    if actual != sha256:
        raise PackError(f"{path} is not the pinned download (SHA-256 {actual}). "
                        "Delete it and run this again.")
    return path


def matches(name: str, patterns: list) -> bool:
    return any(fnmatch.fnmatchcase(name, pattern) for pattern in patterns)


def unpack(archive: Path, inside: str, target: Path, wanted) -> None:
    """Unpacks the wanted files of one folder of a zip. The names given to
    wanted() are relative to that folder."""
    with zipfile.ZipFile(archive) as source:
        for entry in source.infolist():
            name = entry.filename
            if entry.is_dir() or not name.startswith(inside) or not wanted(name[len(inside):]):
                continue
            path = target / name[len(inside):]
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(source.read(entry))


def copy(source: Path, target: Path) -> None:
    if not source.is_file():
        raise PackError(f"{source} is missing. Was everything built?")
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, target)


def git(*arguments) -> list:
    """The lines git prints."""
    result = subprocess.run(["git", *arguments], cwd=ROOT, check=True, capture_output=True)
    return result.stdout.decode("utf-8", errors="replace").splitlines()


def check_build(build: Path) -> None:
    """Only the build without the disc's code can be released."""
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8", errors="replace")
    if not re.search(r"^RETRICKY_BUILD_RELEASE_GAME:BOOL=(ON|TRUE|1)$", cache, re.MULTILINE):
        raise PackError(f"{build} is not a release build. Use the windows-release preset.")
    if not re.search(r"^RETRICKY_SELF_UPDATE:BOOL=(ON|TRUE|1)$", cache, re.MULTILINE):
        raise PackError(f"The launcher in {build} could never update itself. "
                        "Use the windows-release preset.")


def add_programs(build: Path, target: Path) -> None:
    copy(build / "game" / "retricky.exe", target / "retricky.exe")
    copy(build / "launcher" / "retricky-launcher.exe", target / "retricky-launcher.exe")
    shutil.copytree(build / "launcher" / "launcher", target / "launcher")

    # Only the controller pictures that are, or can be, in the repository: Git
    # ignores the ones that come from a game disc (see .gitignore). Other files there
    # are only for making the pictures, and ReTricky does not read the buttons folder.
    icons = ROOT / "assets" / "icons"
    for name in git("ls-files", "--cached", "--others", "--exclude-standard", "assets/icons"):
        if name.startswith("assets/icons/buttons/"):
            continue
        if name.endswith(".png") and (ROOT / name).is_file():
            copy(ROOT / name, target / "icons" / (ROOT / name).relative_to(icons))

    # ReTricky's own title picture, once there is one. It must be drawn for ReTricky
    # altogether: see docs/graphics/title-screen-picture.md.
    title_picture = ROOT / "assets" / "title" / "title-screen.png"
    if title_picture.is_file():
        copy(title_picture, target / "title" / title_picture.name)
        print(f"Packed the title picture {title_picture}. It must hold nothing from the game.")

    # ReTricky's own versions of the game's letters. By name, so that nothing else
    # that is put in that folder gets packed.
    for size in ("large", "medium", "small"):
        copy(ROOT / "assets" / "letters" / f"{size}.png",
             target / "pictures" / "letters" / f"{size}.png")

    (target / "README.txt").write_text(README, encoding="utf-8", newline="\r\n")
    (target / "release-notes.txt").write_text("\n".join(git("log", "-15", "--format=%s")) + "\n",
                                              encoding="utf-8")

    licences = target / "licences"
    copy(ROOT / "LICENSE", licences / "ReTricky.txt")
    copy(ROOT / "THIRD_PARTY.md", licences / "THIRD_PARTY.md")
    copy(ROOT / "third_party" / "smaa" / "LICENSE.txt", licences / "SMAA.txt")
    copy(build / "_deps" / "rmlui-src" / "LICENSE.txt", licences / "RmlUi.txt")
    copy(build / "_deps" / "freetype-src" / "docs" / "FTL.TXT", licences / "FreeType.txt")
    copy(build / "_deps" / "sdl3-src" / "LICENSE.txt", licences / "SDL3.txt")


def add_installer(target: Path, downloads: Path) -> None:
    installer = target / "installer"
    licences = target / "licences"

    compiler = download(COMPILER_URL, COMPILER_SHA256, downloads)
    unpack(compiler, f"{COMPILER_FOLDER}/", installer / "compiler",
           lambda name: matches(name, COMPILER_FILES))
    clang = next((installer / "compiler" / "bin").glob("clang-*.exe"))
    clang.rename(clang.with_name("clang.exe"))
    unpack(compiler, f"{COMPILER_FOLDER}/", licences / "llvm-mingw",
           lambda name: name == "LICENSE.TXT")
    unpack(compiler, f"{COMPILER_FOLDER}/x86_64-w64-mingw32/share/mingw32/",
           licences / "llvm-mingw", lambda name: name.startswith("COPYING"))

    python = download(PYTHON_URL, PYTHON_SHA256, downloads)
    unpack(python, "tools/", installer / "python",
           lambda name: not matches(name, PYTHON_LEFT_OUT) and "__pycache__" not in name)
    copy(installer / "python" / "LICENSE.txt", licences / "Python.txt")

    capstone = download(CAPSTONE_URL, CAPSTONE_SHA256, downloads)
    unpack(capstone, "", installer / "python" / "Lib" / "site-packages",
           lambda name: name.startswith("capstone"))
    copy(next((installer / "python" / "Lib" / "site-packages").glob(
        "capstone-*.dist-info/**/LICENSE.TXT")), licences / "Capstone.txt")

    # The lifter, checked here: the tools it needs and the one runtime header the translated code uses.
    lifter = downloads / f"{lift.LIFTER_NAME}-{lift.LIFTER_TAG}"
    fetching = lift.Lift(xbe=Path(), work=downloads, output=Path(), lifter_dir=lifter)
    fetching.logs_dir.mkdir(parents=True, exist_ok=True)
    fetching.fetch_lifter()
    for path in (lifter / "tools").rglob("*"):
        name = path.relative_to(lifter / "tools").as_posix()
        if (path.is_file() and matches(name, LIFTER_TOOLS)
                and not path.name.startswith("test_") and path.suffix != ".pyc"):
            copy(path, installer / "lifter" / "tools" / name)
    for name in ("templates/runtime/recomp_types.h", "LICENSE", "NOTICE"):
        copy(lifter / name, installer / "lifter" / name)
    copy(lifter / "LICENSE", licences / "xboxrecomp.txt")

    # ReTricky's own part, in the same folders as in the repository.
    for name in ("tools/lifter/lift.py", "tools/lifter/build_game_code.py",
                 *build_game_code.LIBRARY_SOURCES, *build_game_code.LIBRARY_HEADERS):
        copy(ROOT / name, installer / name)
    (installer / build_game_code.VERSION_FILE_NAME).write_text(
        build_game_code.game_code_version() + "\n", encoding="utf-8")


def game_pieces(game_data: Path) -> list:
    """Short pieces from all over the game's program, to look for in ours."""
    program = (game_data / "default.xbe").read_bytes()
    pieces = [program[start:start + 32] for start in range(0, len(program) - 32, 4096)]
    # Empty or repeating pieces could be in any program.
    return [piece for piece in pieces if len(set(piece)) > 12]


def check_for_game_data(target: Path, game_data: Path, version: str) -> None:
    """Stops if anything in the release came from the game disc."""
    files = [path for path in target.rglob("*") if path.is_file()]
    problems = [f"{path.relative_to(target)}: a file type of the game disc"
                for path in files if path.suffix.lower() in FORBIDDEN_EXTENSIONS]
    problems += [f"{path.relative_to(target)}: built from the disc" for path in files
                 if path.stem == "game-code"]

    game = (target / "retricky.exe").read_bytes()
    if version.encode("ascii") not in game:
        problems.append("retricky.exe: does not go with the packed installer. Build it again")

    if (game_data / "default.xbe").is_file():
        sizes = {}
        for path in game_data.rglob("*"):
            if path.is_file() and path.stat().st_size > 0:
                sizes.setdefault(path.stat().st_size, []).append(path)
        for path in files:
            for original in sizes.get(path.stat().st_size, []):
                if path.read_bytes() == original.read_bytes():
                    problems.append(f"{path.relative_to(target)}: the same as {original.name} "
                                    "on the disc")
        for name in ("retricky.exe", "retricky-launcher.exe"):
            program = (target / name).read_bytes()
            if any(piece in program for piece in game_pieces(game_data)):
                problems.append(f"{name}: holds a piece of the game's own program")
    else:
        print("There is no game-data folder here, so the files were not compared with the "
              "disc's own.")

    if problems:
        raise PackError("This must not be released:\n  " + "\n  ".join(problems))


def write_zip(folder: Path, path: Path) -> None:
    unfinished = path.with_name(path.name + ".part")
    with zipfile.ZipFile(unfinished, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for file in sorted(folder.rglob("*")):
            if file.is_file():
                archive.write(file, Path(folder.name) / file.relative_to(folder))
    unfinished.replace(path)


def project_version() -> str:
    text = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    return re.search(r"project\(ReTricky\s+VERSION (\S+)", text).group(1)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--build", type=Path, required=True,
                        help="the build folder of the windows-release preset")
    parser.add_argument("--output", type=Path, default=ROOT / "build" / "release",
                        help="where the zip and its unpacked folder go")
    parser.add_argument("--downloads", type=Path, default=ROOT / "build" / "release-downloads",
                        help="where the downloads are kept for the next time")
    parser.add_argument("--game-data", type=Path, default=ROOT / "game-data",
                        help="the files from your disc, to check that none are packed")
    arguments = parser.parse_args()

    name = f"ReTricky-{project_version()}-windows-x64"
    folder = arguments.output / name
    try:
        check_build(arguments.build)
        shutil.rmtree(folder, ignore_errors=True)
        folder.mkdir(parents=True)
        add_programs(arguments.build, folder)
        add_installer(folder, arguments.downloads.resolve())
        print("Checking that nothing comes from the disc...", flush=True)
        check_for_game_data(folder, arguments.game_data, build_game_code.game_code_version())
        print("Writing the zip...", flush=True)
        archive = arguments.output / f"{name}.zip"
        write_zip(folder, archive)
    except (PackError, lift.LiftError, OSError, subprocess.CalledProcessError) as error:
        print(f"Not packed. {error}")
        return 1
    print(f"Packed {archive} ({archive.stat().st_size / 1e6:.0f} MB)")
    print(f"To publish it: make a release with the tag v{project_version()} on GitHub and attach "
          "the zip.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
