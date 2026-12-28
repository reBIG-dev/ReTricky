"""The parts of a release that only Macs have, for pack_release.py.

On a Mac ReTricky is one app, ReTricky.app, which is really a folder:

    Contents/Info.plist   what macOS wants to know about the app
    Contents/MacOS        the launcher and the game
    Contents/Resources    everything else, laid out as beside the programs on Windows

All programs in it run on both kinds of Mac, Apple silicon and Intel. macOS only starts
an app whose files are as they were when it was signed, so nothing may be written into it
later: the player's files go elsewhere (input/include/retricky/input/program_folders.h).

The signature is an "ad hoc" one, which names nobody and costs nothing (D-009 in
docs/decisions.md). Players have to allow the app once, as README below explains.
"""

import plistlib
import shutil
import subprocess
from pathlib import Path

from packing import ROOT, PackError, add_capstone, copy, copy_program, download, matches, unpack

APP_NAME = "ReTricky.app"
OLDEST_MACOS = "13.0"  # As in the macos-release preset; the compiler needs it too.

# The downloads. Changing one of these is a decision to record in docs/decisions.md and
# THIRD_PARTY.md. Zig is there once for each kind of processor; the others are for both.
PYPI = "https://files.pythonhosted.org/packages/"
ZIGS = {
    "arm64": (PYPI + "ea/e1/4a9a97324fcf2d292c14a2e0121ea0df86c01d0c307ea24fa35aebaccd15/"
              "ziglang-0.17.1-py3-none-macosx_13_0_arm64.whl",
              "09953b6af7f64168b915180a42774f520f92d86ef6331b28e33915c7e1f0bb23"),
    "x86_64": (PYPI + "17/f6/f4dfc8cf0e510980fda251a8edf99823b9446f5d7a2a6a24801e55e09c28/"
               "ziglang-0.17.1-py3-none-macosx_13_0_x86_64.whl",
               "4e0b4b9c02b8d0d220e9948010f860b62ff11d96abb39762eca5fa2ef3f7bc97"),
}
CAPSTONE_URL = (PYPI + "da/f3/43f4dbfc36c7740d512621a9d42b276ac21bb6ca7cb974d4c8a19060d387/"
                "capstone-5.0.9-py3-none-macosx_10_9_universal2.whl")
CAPSTONE_SHA256 = "58a874d9a6cb15122135b1385a782e5b54c8a4d9396161b6498465046d2e0442"
PYTHON_VERSION = "3.14"
PYTHON_URL = "https://www.python.org/ftp/python/3.14.11/python-3.14.11-macos11.pkg"
PYTHON_SHA256 = "ce89b7aaf6567e80fb08ff2e99626c5779ebf40cba81bcae477060a4b7eefbf9"

# What the installer uses of Zig: C for Macs, and no more.
ZIG_FILES = [
    "lib/*.zig", "lib/std/*", "lib/compiler/*", "lib/compiler_rt/*", "lib/c/*",
    "lib/include/*.h", "lib/libc/darwin/*", "lib/libc/include/any-darwin-any/*",
]

# Zig is many tools in one program. This starts it as the C compiler, for the kind of
# processor the launcher runs on.
ZIG_STARTER = f"""#!/bin/sh
here="$(dirname "$0")"
if [ "$(uname -m)" = arm64 ]; then
    exec "$here/../zig" cc -target aarch64-macos.{OLDEST_MACOS} "$@"
else
    exec "$here/../zig" cc -target x86_64-macos.{OLDEST_MACOS} "$@"
fi
"""

# What it does not use of Python's library.
PYTHON_LEFT_OUT = [
    *[f"{name}/*" for name in (
        "_pyrepl", "asyncio", "config-*", "curses", "dbm", "ensurepip", "idlelib", "pydoc_data",
        "site-packages", "sqlite3", "test", "tkinter", "turtledemo", "unittest", "venv",
        "wsgiref", "xmlrpc")],
    *[f"lib-dynload/{name}.*" for name in (
        "_asyncio", "_ctypes_test", "_curses", "_curses_panel", "_dbm", "_gdbm", "_hashlib",
        "_sqlite3", "_ssl", "_test*", "_tkinter", "_xx*", "_zoneinfo", "pyexpat", "readline",
        "xx*")],
    "*/__pycache__/*", "__pycache__/*",
]

README = """ReTricky for Mac

You need macOS 13 (Ventura) or newer, on a Mac with Apple silicon or an Intel processor.

1. Move ReTricky to your Applications folder.
2. Open it. The first time, macOS says that it could not check ReTricky, because it is
   not signed with a paid Apple account. Close that message, open System Settings,
   Privacy & Security, scroll down to the line about ReTricky and press Open Anyway.
3. Press Insert Disk and choose the image (.iso) of your own SSX Tricky disc
   (Xbox, USA).
4. Wait until it is installed. The files are copied from the image and the game
   is built from them on your Mac, which takes a few minutes, once. You need
   about 4 GB of free space.
5. Press Start Game.

Your saves, settings, mods and logs are in the folder ReTricky in your Library. To open
it, choose Go, Go to Folder in the Finder and type:

    ~/Library/Application Support/ReTricky

When a new version is out, the launcher says so. Press Update to install it:
your saves, settings, mods and installed game stay as they are.

Don't share that folder once the game is installed: game-data and
game-code.dylib are made from your own disc. Share the zip instead.

To remove ReTricky, delete the app and that folder.

ReTricky is free software under the GPL, version 3 or later. The licences are in the app:
hold Control, click it, choose Show Package Contents and open Contents, Resources, licences.
"""


def run(*command) -> None:
    result = subprocess.run([str(part) for part in command], capture_output=True, text=True)
    if result.returncode != 0:
        raise PackError(f"{command[0]} stopped: {result.stderr.strip() or result.stdout.strip()}")


def add_info(contents: Path, version: str) -> None:
    """Info.plist and the icon."""
    make_icon(ROOT / "assets" / "branding" / "retricky-icon.png",
              contents / "Resources" / "ReTricky.icns")
    info = {
        "CFBundleName": "ReTricky",
        "CFBundleDisplayName": "ReTricky",
        "CFBundleIdentifier": "io.github.rebig-dev.retricky",
        "CFBundleExecutable": "retricky-launcher",
        "CFBundleIconFile": "ReTricky",
        "CFBundlePackageType": "APPL",
        "CFBundleInfoDictionaryVersion": "6.0",
        "CFBundleShortVersionString": version,
        "CFBundleVersion": version,
        "LSMinimumSystemVersion": OLDEST_MACOS,
        "LSApplicationCategoryType": "public.app-category.games",
        "LSSupportsGameMode": True,
        "NSHighResolutionCapable": True,
        "NSPrincipalClass": "NSApplication",
    }
    (contents / "Info.plist").write_bytes(plistlib.dumps(info))


def make_icon(picture: Path, icon: Path) -> None:
    """An icon file with the picture in each size macOS shows, up to its own of 256.
    "@2x" is for screens with twice as many pixels."""
    sizes = icon.with_suffix(".iconset")
    sizes.mkdir(parents=True)
    for size in (16, 32, 128, 256):
        run("sips", "-z", size, size, picture, "--out", sizes / f"icon_{size}x{size}.png")
        if size < 256:
            run("sips", "-z", size * 2, size * 2, picture,
                "--out", sizes / f"icon_{size}x{size}@2x.png")
    run("iconutil", "--convert", "icns", sizes, "--output", icon)
    shutil.rmtree(sizes)


def add_tools(installer: Path, licences: Path, downloads: Path) -> None:
    """The compiler, Python and the disassembler for Macs."""
    add_zig(installer / "compiler", licences / "Zig", downloads)
    add_python(installer / "python", licences, downloads)
    # Beside the lifter's tools, because the lifter runs from there.
    add_capstone(download(CAPSTONE_URL, CAPSTONE_SHA256, downloads),
                 installer / "lifter", licences)


def add_zig(folder: Path, licences: Path, downloads: Path) -> None:
    programs = []
    for processor, (url, sha256) in ZIGS.items():
        zig = download(url, sha256, downloads)
        unpack(zig, "ziglang/", folder / processor, lambda name: name == "zig")
        programs.append(folder / processor / "zig")

    # The two programs become one; the other files are the same for both.
    run("lipo", "-create", *programs, "-output", folder / "zig")
    (folder / "zig").chmod(0o755)
    for program in programs:
        shutil.rmtree(program.parent)
    unpack(zig, "ziglang/", folder, lambda name: matches(name, ZIG_FILES))
    unpack(zig, "ziglang/", licences, lambda name: name == "LICENSE")

    # The launcher starts bin/clang on every system.
    starter = folder / "bin" / "clang"
    starter.parent.mkdir()
    starter.write_text(ZIG_STARTER, encoding="utf-8")
    starter.chmod(0o755)


def add_python(folder: Path, licences: Path, downloads: Path) -> None:
    """Python from its official installer, without installing it."""
    package = download(PYTHON_URL, PYTHON_SHA256, downloads)
    unpacked = downloads / "python-unpacked"
    shutil.rmtree(unpacked, ignore_errors=True)
    run("pkgutil", "--expand-full", package, unpacked)
    source = unpacked / "Python_Framework.pkg" / "Payload" / "Versions" / PYTHON_VERSION

    program = folder / "python"
    library = folder / f"libpython{PYTHON_VERSION}.dylib"
    copy_program(source / "Resources" / "Python.app" / "Contents" / "MacOS" / "Python", program)
    copy_program(source / "Python", library)
    # It looks for its library where the installer would have put it.
    run("install_name_tool", "-change",
        f"/Library/Frameworks/Python.framework/Versions/{PYTHON_VERSION}/Python",
        f"@executable_path/{library.name}", program)

    modules = source / "lib" / f"python{PYTHON_VERSION}"
    for path in modules.rglob("*"):
        name = path.relative_to(modules).as_posix()
        if path.is_file() and not path.is_symlink() and not matches(name, PYTHON_LEFT_OUT):
            copy(path, folder / "lib" / modules.name / name)
    copy(modules / "LICENSE.txt", licences / "Python.txt")
    shutil.rmtree(unpacked)


def sign(app: Path) -> None:
    """Signs every program in the app, and then the app with all its files."""
    resources = app / "Contents" / "Resources" / "installer"
    programs = [resources / "compiler" / "zig", resources / "python" / "python",
                *resources.rglob("*.dylib"), *resources.rglob("*.so"),
                app / "Contents" / "MacOS" / "retricky"]
    for path in (*programs, app):
        run("codesign", "--force", "--sign", "-", path)
    run("codesign", "--verify", "--strict", app)
