#!/usr/bin/env python3
"""Translates the game's executable (default.xbe) into C source code.

ReTricky uses the xboxrecomp lifter for this step (docs/decisions.md, D-001).
The lifter is pinned to one exact version so every install produces the same
code. This script:

  1. fetch      Downloads the pinned lifter (needs git), or checks a copy you already have.
  2. parse      Reads the XBE layout.
  3. disasm     Disassembles the code and finds every function.
  4. classify   Sorts functions into game code, Xbox libraries and C runtime.
  5. translate  Writes the C source code.

Each step records that it finished, so if the script is stopped it carries on
from where it left off. Use --force to start again.

Typical use, after `rtinstall extract` has put the game files in game-data/:

    python tools/lifter/lift.py --xbe game-data/default.xbe --work build/lift

The C files end up in game/recomp/generated/ (ignored by Git: they are
translated game code and must never be committed or shared). A summary with
the versions and hashes of everything involved is written to
game/recomp/generated/lift.json, so two installs can be compared.
"""

import argparse
import hashlib
import json
import os
import platform
import shutil
import subprocess
import sys
import time
from pathlib import Path

# The pinned lifter. Changing any of these is a decision to record in docs/decisions.md.
LIFTER_NAME = "xboxrecomp"
LIFTER_REPOSITORY = "https://github.com/sp00nznet/xboxrecomp.git"
LIFTER_TAG = "v0.19.0"
LIFTER_COMMIT = "e71693bb389e604cefd2f39dc35cc18b1a8ff5c2"
# SHA-256 over the lifter's tools/ folder (see tree_hash below). This lets a copy
# that was not obtained with git, such as a release download, be checked too.
LIFTER_TOOLS_HASH = "806007806c065fbb462b94363cb2e2f1a3f1c5e6b8f215f1728803aa57a3e089"
CAPSTONE_VERSION = "5.0.9"

REPOSITORY_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_OUTPUT = REPOSITORY_ROOT / "game" / "recomp" / "generated"
STEPS = ["fetch", "parse", "disasm", "classify", "translate"]

# Extra options for the translate step. Changing these makes the next run redo
# that step (see translate_is_current).
#   --back-edge-yield: at every loop, check whether another game thread is
#     waiting for the CPU (the runtime runs one game thread at a time, like the
#     Xbox's single CPU; see runtime/kernel/src/guest_cpu.h).
TRANSLATE_OPTIONS = ["--back-edge-yield"]

# Game functions ReTricky supplies itself instead of translating them, by their
# address in the USA default.xbe. The translated code calls ReTricky's version,
# named here, wherever the game called the original. The replacements are in
# game/main/replaced_functions.cpp. Changing this list also redoes the
# translate step.
REPLACED_FUNCTIONS = {
    # Controllers: the game's USB driver talks to the Xbox's USB chip, which
    # does not exist on a PC. ReTricky reads controllers through the host instead.
    "0x0017FF2C": "replaced_XInitDevices",  # XInitDevices(count, device types)
    "0x00180C59": "replaced_XGetDevices",
    "0x00180C7B": "replaced_XGetDeviceChanges",
    "0x00180916": "replaced_XInputOpen",
    "0x0018098B": "replaced_XInputClose",
    "0x00180997": "replaced_XInputGetCapabilities",
    "0x00180B89": "replaced_XInputGetState",
    "0x00180BFA": "replaced_XInputSetState",
    # The renderer's display mode (normal, letterboxed or 16:9 TV). ReTricky
    # sets the picture's real shape so the 3D scene fills wide screens.
    "0x000F9EA0": "replaced_SetDisplayMode",
    # D3DXMatrixPerspectiveFovLH: the camera's view. ReTricky can move its far
    # end out, for a longer draw distance.
    "0x0017770D": "replaced_PerspectiveFov",
    # Direct3D: the game's Direct3D sends commands to the Xbox graphics chip.
    # ReTricky replaces the functions that do so and draws through the host.
    # See docs/graphics/direct3d-replacement.md.
    "0x00166FE0": "replaced_SetRenderState_Simple",
    "0x00167170": "replaced_SetRenderState_CullMode",
    "0x00167300": "replaced_SetRenderState_Unknown167300",
    "0x00167450": "replaced_SetRenderState_FillMode",
    "0x00167C90": "replaced_SetRenderState_ZEnable",
    "0x00167D00": "replaced_SetRenderState_StencilEnable",
    "0x00167D80": "replaced_SetRenderState_StencilFail",
    "0x001688D0": "replaced_Present",
    "0x00168A60": "replaced_Clear",
    "0x00168E30": "replaced_SetGammaRamp",
    "0x00169010": "replaced_GetVisibilityTestResult",
    "0x00169100": "replaced_Reset",
    "0x00169420": "replaced_GetBackBuffer",
    "0x00169460": "replaced_SetViewport",
    "0x001695C0": "replaced_SetTexture",
    "0x00169720": "replaced_BeginVisibilityTest",
    "0x00169750": "replaced_EndVisibilityTest",
    "0x00169A00": "replaced_DrawVertices",
    "0x00169AA0": "replaced_DrawIndexedVertices",
    "0x00169D10": "replaced_SetVertexData4f",
    "0x0016A530": "replaced_SetShaderConstantMode",
    "0x0016A770": "replaced_SetVertexShader",
    "0x0016A850": "replaced_SetVertexShaderConstant",
    "0x0016A8F0": "replaced_SetVertexShaderInput",
    "0x0016AB90": "replaced_SetPixelShader",
    "0x0016B070": "replaced_VertexBuffer_Lock",
    "0x0016B0E0": "replaced_Direct3D_CreateDevice",
    "0x0016B1C0": "replaced_Surface_LockRect",
    "0x0016B680": "replaced_MakeCommandBufferSpace",
    # DirectSound: the game's DirectSound plays sound on the Xbox audio chip.
    # ReTricky replaces the functions the game calls and plays sound through the host.
    "0x00179837": "replaced_DirectSoundCreate",
    "0x00178960": "replaced_DirectSound_Release",
    "0x00179707": "replaced_DirectSound_CreateSoundBuffer",
    "0x001798D5": "replaced_DirectSoundCreateBuffer",
    "0x00178976": "replaced_SoundBuffer_Release",
    "0x001793CD": "replaced_SoundBuffer_SetBufferData",
    "0x00179391": "replaced_SoundBuffer_Play",
    "0x001793B5": "replaced_SoundBuffer_Stop",
    "0x00178E99": "replaced_SoundBuffer_GetStatus",
    "0x00178EB5": "replaced_SoundBuffer_GetCurrentPosition",
    "0x00178E21": "replaced_SoundBuffer_SetVolume",
    "0x00178E3D": "replaced_SoundBuffer_Method178E3D",
    "0x00178E59": "replaced_SoundBuffer_SetMixBinVolumes",
    "0x00178E79": "replaced_SoundBuffer_Method178E79",
    "0x00178ED5": "replaced_SoundBuffer_Method178ED5",
    "0x00179375": "replaced_SoundBuffer_Method179375",
}

# Function starts the lifter's detector misses, by address in the USA
# default.xbe. The game only reaches these through function pointers, so
# nothing calls them directly. Changing this list redoes the disasm, classify
# and translate steps.
EXTRA_FUNCTION_STARTS = {
    # Its address is passed to other game code as a callback (0x00117A04 and
    # three more places); the game calls it while loading a level.
    "0x001175F0": "callback used when loading a level",
    # A short thunk whose address is pushed at 0x00165F10.
    "0x00166F30": "thunk whose address is pushed at 0x00165F10",
}


class LiftError(Exception):
    """A step failed. The message says what went wrong and what to do."""


def tree_hash(folder: Path) -> str:
    """SHA-256 over every file in a folder: its path relative to the folder, then its bytes.

    Files are sorted by their relative path as plain text (forward slashes, case
    sensitive), so the order is the same on every operating system. Python bytecode
    caches are skipped, so the result only depends on the folder's real contents.
    """
    digest = hashlib.sha256()
    files = {
        path.relative_to(folder).as_posix(): path
        for path in folder.rglob("*")
        if path.is_file() and "__pycache__" not in path.parts
    }
    for relative in sorted(files):
        digest.update(relative.encode("utf-8") + b"\0")
        digest.update(files[relative].read_bytes())
        digest.update(b"\0")
    return digest.hexdigest()


def file_hash(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def run(command: list, working_directory: Path, log_path: Path) -> None:
    """Runs a command, writing its output to a log file. Raises LiftError if it fails."""
    with log_path.open("w", encoding="utf-8") as log:
        result = subprocess.run(command, cwd=working_directory, stdout=log,
                                stderr=subprocess.STDOUT)
    if result.returncode != 0:
        raise LiftError(f"{' '.join(str(part) for part in command[:4])} failed "
                        f"(exit code {result.returncode}). See {log_path}")


class Lift:
    def __init__(self, xbe: Path, work: Path, output: Path, lifter_dir: Path):
        self.xbe = xbe
        self.work = work
        self.output = output
        self.lifter_dir = lifter_dir
        self.venv_dir = work / "python"
        self.analysis_dir = work / "analysis"
        self.logs_dir = work / "logs"
        self.done_file = work / "steps_done.json"
        self.timings = {}

    # ----- bookkeeping -----

    def steps_done(self) -> list:
        if self.done_file.exists():
            return json.loads(self.done_file.read_text(encoding="utf-8"))
        return []

    def mark_done(self, step: str) -> None:
        done = self.steps_done()
        if step not in done:
            done.append(step)
        self.done_file.write_text(json.dumps(done), encoding="utf-8")

    def python(self) -> str:
        scripts = "Scripts" if platform.system() == "Windows" else "bin"
        return str(self.venv_dir / scripts / "python")

    def lifter_module(self, module: str, *arguments) -> list:
        return [self.python(), "-m", f"tools.{module}", *[str(a) for a in arguments]]

    # ----- steps -----

    def fetch(self) -> None:
        if not (self.lifter_dir / "tools").is_dir():
            if shutil.which("git") is None:
                raise LiftError("git is needed to download the lifter. Install git, or pass "
                                "--lifter-dir with a copy of xboxrecomp " + LIFTER_TAG)
            self.lifter_dir.parent.mkdir(parents=True, exist_ok=True)
            # autocrlf=false keeps the files byte-identical on Windows, so the hash check works.
            run(["git", "-c", "core.autocrlf=false", "clone", "--depth", "1",
                 "--branch", LIFTER_TAG, LIFTER_REPOSITORY,
                 str(self.lifter_dir)], self.work, self.logs_dir / "fetch.log")

        actual = tree_hash(self.lifter_dir / "tools")
        if actual != LIFTER_TOOLS_HASH:
            raise LiftError(f"The lifter in {self.lifter_dir} is not {LIFTER_NAME} {LIFTER_TAG} "
                            f"(tools/ hash {actual}). Delete that folder and run again to "
                            "download the right version.")

        if not Path(self.python()).exists():
            run([sys.executable, "-m", "venv", str(self.venv_dir)],
                self.work, self.logs_dir / "venv.log")
        run([self.python(), "-m", "pip", "install", "--disable-pip-version-check",
             f"capstone=={CAPSTONE_VERSION}"], self.work, self.logs_dir / "pip.log")

    def parse(self) -> None:
        shutil.copyfile(self.xbe, self.analysis_dir / "default.xbe")
        run(self.lifter_module("xbe_parser", self.analysis_dir / "default.xbe",
                               "--json", self.analysis_dir / "default_analysis.json",
                               "--quiet"),
            self.lifter_dir, self.logs_dir / "parse.log")

    def disasm(self) -> None:
        run(self.lifter_module("disasm", self.analysis_dir / "default.xbe",
                               "--output", self.analysis_dir / "disasm",
                               "--analysis-json", self.analysis_dir / "default_analysis.json",
                               "--seed-functions", self.write_extra_function_starts()),
            self.lifter_dir, self.logs_dir / "disasm.log")

    def extra_function_starts_file(self) -> Path:
        return self.analysis_dir / "extra_function_starts.json"

    def extra_function_starts_json(self) -> str:
        entries = [{"start": address, "reason": reason}
                   for address, reason in sorted(EXTRA_FUNCTION_STARTS.items())]
        return json.dumps(entries, indent=2) + "\n"

    def write_extra_function_starts(self) -> Path:
        """Writes EXTRA_FUNCTION_STARTS as the seed file the lifter's detector reads."""
        path = self.extra_function_starts_file()
        path.write_text(self.extra_function_starts_json(), encoding="utf-8")
        return path

    def classify(self) -> None:
        disasm = self.analysis_dir / "disasm"
        run(self.lifter_module("func_id", self.analysis_dir / "default.xbe",
                               "--functions", disasm / "functions.json",
                               "--strings", disasm / "strings.json",
                               "--xrefs", disasm / "xrefs.json",
                               "--output", self.analysis_dir / "func_id"),
            self.lifter_dir, self.logs_dir / "classify.log")

    def translate(self) -> None:
        if self.output.exists():
            shutil.rmtree(self.output)
        self.output.mkdir(parents=True)
        run(self.lifter_module("recomp", self.analysis_dir / "default.xbe",
                               "--game-name", "ReTricky", "--all", "--split", "1000",
                               "--output-dir", self.analysis_dir / "recomp",
                               "--gen-dir", self.output,
                               "--disasm-dir", self.analysis_dir / "disasm",
                               "--func-id-dir", self.analysis_dir / "func_id",
                               "--manual-functions", self.write_replaced_functions(),
                               *TRANSLATE_OPTIONS),
            self.lifter_dir, self.logs_dir / "translate.log")
        self.write_summary()

    def write_replaced_functions(self) -> Path:
        """Writes REPLACED_FUNCTIONS as the JSON file the lifter reads."""
        path = self.analysis_dir / "replaced_functions.json"
        path.write_text(json.dumps(REPLACED_FUNCTIONS, indent=2) + "\n", encoding="utf-8")
        return path

    def write_summary(self) -> None:
        generated = sorted(p for p in self.output.iterdir() if p.suffix in (".c", ".h"))
        # The lifter writes Windows line endings on Windows. Use \n everywhere so the
        # files, and the hashes below, are identical on every operating system.
        for path in generated:
            path.write_bytes(path.read_bytes().replace(b"\r\n", b"\n"))
        if not any(p.suffix == ".c" for p in generated):
            raise LiftError(f"The lifter produced no C files. See {self.logs_dir / 'translate.log'}")
        summary = {
            "lifter": {"name": LIFTER_NAME, "tag": LIFTER_TAG, "tools_hash": LIFTER_TOOLS_HASH},
            "translate_options": TRANSLATE_OPTIONS,
            "replaced_functions": REPLACED_FUNCTIONS,
            "extra_function_starts": EXTRA_FUNCTION_STARTS,
            "capstone": CAPSTONE_VERSION,
            "python": platform.python_version(),
            "xbe_sha256": file_hash(self.xbe),
            "files": {p.name: file_hash(p) for p in generated},
        }
        (self.output / "lift.json").write_text(json.dumps(summary, indent=2) + "\n",
                                               encoding="utf-8")

    # ----- driver -----

    def translate_is_current(self) -> bool:
        """True if the C files were written with today's TRANSLATE_OPTIONS and
        REPLACED_FUNCTIONS."""
        summary = self.output / "lift.json"
        if not summary.exists():
            return False
        recorded = json.loads(summary.read_text(encoding="utf-8"))
        return (recorded.get("translate_options", []) == TRANSLATE_OPTIONS
                and recorded.get("replaced_functions", {}) == REPLACED_FUNCTIONS)

    def run_all(self, force: bool) -> None:
        for folder in (self.work, self.analysis_dir, self.logs_dir):
            folder.mkdir(parents=True, exist_ok=True)
        if force and self.done_file.exists():
            self.done_file.unlink()
        # New extra function starts: find the functions again, then everything after.
        seeds = self.extra_function_starts_file()
        if "disasm" in self.steps_done() and (
                not seeds.exists()
                or seeds.read_text(encoding="utf-8") != self.extra_function_starts_json()):
            done = [step for step in self.steps_done()
                    if step not in ("disasm", "classify", "translate")]
            self.done_file.write_text(json.dumps(done), encoding="utf-8")
        if "translate" in self.steps_done() and not self.translate_is_current():
            done = [step for step in self.steps_done() if step != "translate"]
            self.done_file.write_text(json.dumps(done), encoding="utf-8")

        for step in STEPS:
            if step in self.steps_done():
                print(f"  {step:10} already done")
                continue
            print(f"  {step:10} ...", end="", flush=True)
            started = time.monotonic()
            getattr(self, step)()
            self.mark_done(step)
            print(f" done in {time.monotonic() - started:.0f} s")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--xbe", type=Path, required=True,
                        help="the game's default.xbe (from `rtinstall extract`)")
    parser.add_argument("--work", type=Path, required=True,
                        help="folder for downloads, analysis files and logs")
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT,
                        help=f"where to write the C files (default: {DEFAULT_OUTPUT})")
    parser.add_argument("--lifter-dir", type=Path,
                        help="an existing copy of the pinned lifter (default: <work>/xboxrecomp)")
    parser.add_argument("--force", action="store_true", help="redo every step")
    arguments = parser.parse_args()

    if not arguments.xbe.is_file():
        print(f"Error: {arguments.xbe} does not exist. Run `rtinstall extract` first.",
              file=sys.stderr)
        return 1

    work = arguments.work.resolve()
    lift = Lift(xbe=arguments.xbe.resolve(), work=work, output=arguments.output.resolve(),
                lifter_dir=(arguments.lifter_dir or work / "xboxrecomp").resolve())
    print(f"Translating {arguments.xbe} with {LIFTER_NAME} {LIFTER_TAG}")
    try:
        lift.run_all(arguments.force)
    except LiftError as error:
        print(f"\nError: {error}", file=sys.stderr)
        return 1
    print(f"C source written to {lift.output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
