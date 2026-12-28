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
import re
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

    # Sets the same numbers one by one, for the black bars that close in while
    # the game shows the course before a race.
    "0x00103D40": "replaced_SetDisplaySettings",

    # D3DXMatrixPerspectiveFovLH: the camera's view. ReTricky can move its far
    # end out, for a longer draw distance.
    "0x0017770D": "replaced_PerspectiveFov",

    # The race camera's view from the rider's eyes, while a button is held.
    # ReTricky can make it the usual view (first person).
    "0x000783D0": "replaced_EyesView",

    # The falling snow's wind, set right after the game rolls for snow. ReTricky
    # can make it snow every time or never there.
    "0x000DE8B0": "replaced_SetSnowfallWind",

    # Riders' stats, for the Full stats and Broken stats cheats
    # (game/main/rider_stats.cpp): the averages the game works out right before
    # it sets up a rider for a race, and the numbers on the stats bars.
    "0x00072880": "replaced_AverageStats",
    "0x0006AC70": "replaced_StatsForBars",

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

# Faster versions of three small helpers in the header the lifter writes, as
# (original text, replacement). The game's 3D maths uses them for every vertex
# it works out itself (riders and shadows), and the originals took a fifth of
# the game's own time in a race. They give the same results:
#   - 16-byte loads and stores as one piece instead of four, which the
#     processor could not pass straight from a store to the next load;
#   - the shuffle as the one instruction it is. The lifter always writes its
#     last argument as a plain number, which that instruction needs.
# Changing this list also redoes the translate step.
HEADER_NAME = "recomp_types.h"
HEADER_CHANGES = [
    ("""\
    r.u[0] = MEM32(addr);      r.u[1] = MEM32(addr + 4);
    r.u[2] = MEM32(addr + 8);  r.u[3] = MEM32(addr + 12);
""", """\
    memcpy(&r, (const void *)XBOX_PTR(addr), sizeof(r));
"""),
    ("""\
    MEM32(addr)      = v.u[0]; MEM32(addr + 4)  = v.u[1];
    MEM32(addr + 8)  = v.u[2]; MEM32(addr + 12) = v.u[3];
""", """\
    memcpy((void *)XBOX_PTR(addr), &v, sizeof(v));
"""),
    # Processors without the instruction keep the original function.
    ("""\
static inline RecompXmm XMM_SHUFFLE(RecompXmm a, RecompXmm b, uint32_t imm) {
    RecompXmm r;
""", """\
#if defined(_M_X64) || defined(__x86_64__)
#define XMM_SHUFFLE(a, b, imm) \\
    RECOMP_XM_FROM128(_mm_shuffle_ps(RECOMP_XM_A(a), RECOMP_XM_B(b), (imm)))
#else
#define XMM_SHUFFLE recomp_xmm_shuffle_scalar
#endif
static inline RecompXmm recomp_xmm_shuffle_scalar(RecompXmm a, RecompXmm b, uint32_t imm) {
    RecompXmm r;
"""),
]

# Game functions that keep the CPU from start to end: the checks that
# --back-edge-yield puts in their loops are taken out again. For functions that
# go wrong if another game thread runs halfway through. That could happen on the
# Xbox too, but hardly ever did, because its threads are not switched at loops.
# By address in the USA default.xbe; changing this list also redoes the
# translate step.
UNINTERRUPTED_FUNCTIONS = {
    # Marks the file as waiting to be loaded before it has copied the file's
    # name. If the thread that loads files ran between the two, it opened a file
    # without a name, and the game crashed on the missing file.
    "0x001297D0": "adds a file to the list of files to load",
}

# Game functions that ReTricky runs something before or after, by their address in the
# USA default.xbe. The game's own is still translated, under another name, and is given
# to retricky_run_wrapped_function in game/main/wrapped_functions.cpp, which decides
# when to run it. That goes for every call, direct or through a pointer. Changing this
# list also redoes the translate step.
WRAPPED_FUNCTIONS = {
    # For custom maps and custom textures (game/main/custom_maps.cpp, custom_textures.cpp).
    "0x00031980": "whether a rider has come to rest after the finish",
    "0x00049960": "gives a prop of a course an effect",
    "0x0006C9A0": "writes the results of a race into the records",
    "0x000812D0": "draws a venue's screen on Select Venue",
    "0x00085000": "shows a menu's button prompts",
    "0x00085D50": "a menu's update of each frame",
    "0x00086170": "makes a menu's button prompts",
    "0x000987A0": "Select Venue: a venue is accepted",
    "0x00099530": "Select Venue is entered",
    "0x000995E0": "Select Venue comes back",
    "0x00099600": "Select Venue: another venue is in view",
    "0x000A68B0": "draws a line of text in a menu",
    "0x000E5990": "saves the game",
    "0x0014FEC0": "finds a text of the language file by its number",
}
WRAPPED_FUNCTION_RUNNER = \
    "void retricky_run_wrapped_function(uint32_t address, void (*original)(void));"

# Where the game reads a rider's detailed stats while it works out how the rider
# rides: by function, in the USA default.xbe, and by stat (the byte's place after
# the start of what the game keeps for a rider in a race). These reads call
# retricky_rider_stat in game/main/rider_stats.cpp, which can answer with more
# than the byte holds. Only the stats behind the bars are here. For each read
# there is the highest percentage it may answer with: past that, the formula
# would turn against the rider. Changing this list also redoes the translate step.
NO_LIMIT = 1000  # 500 stat points, the most there are.
RIDER_STAT_READS = {
    "0x0001F5B0": {"0x1A": [NO_LIMIT]},
    "0x0001FAB0": {"0x1A": [NO_LIMIT]},

    # The second: how much of a spin is kept. From 345 percent on it would only
    # get faster and faster.
    "0x00020080": {"0x1A": [NO_LIMIT, 200]},
    "0x00026EF0": {"0xE": [NO_LIMIT]},

    # 0xE: drag on the snow, below zero from 234 percent on. 0x11: speed lost by
    # carving, which grows with the stat. 0x19: drag that grows with the speed
    # squared, below zero from 443 percent on.
    "0x00027230": {"0xE": [230], "0x11": [100], "0x19": [400]},
    "0x000274B0": {"0x13": [NO_LIMIT]},
    "0x00031910": {"0x12": [NO_LIMIT]},
    "0x000329E0": {"0x1D": [NO_LIMIT]},
    "0x00038530": {"0x12": [NO_LIMIT]},
    "0x00039E60": {"0x1A": [NO_LIMIT]},
    "0x0003A000": {"0x14": [NO_LIMIT, NO_LIMIT]},

    # How much a crooked landing counts, below zero from 197 percent on.
    "0x0003C360": {"0x16": [195]},
    "0x00047550": {"0x14": [NO_LIMIT, NO_LIMIT]},
}
RIDER_STAT_FUNCTION = "uint32_t retricky_rider_stat(uint32_t address, uint32_t most);"

# The two ways the lifter writes such a read (not from the stack, which has other
# numbers at the same places). The second only fills the lowest
# byte of a register, which the game has cleared just before.
RIDER_STAT_READ = (r"(?:ZX8\(MEM8\((?P<full>e[a-d]x \+ {place})\)\)"
                   r"|SET_LO8\((?P<register>e\w\w), MEM8\((?P<low>e[a-d]x \+ {place})\)\);)")

# The game's own helper for the same sum, which only the riders' code uses. It
# takes the stat as an argument and reads one byte of it; now it reads it all.
STAT_SHARE_FUNCTION = "0x0001ED20"
STAT_SHARE_READ = ("ZX8(MEM8(esp + 0xC))", "MEM32(esp + 0xC)")

# Where the game reads the speeds it holds every rider to: by function, the text
# the lifter writes and what takes its place. retricky_rider_speed in
# game/main/rider_stats.cpp raises them for a player with broken stats. Changing
# this list also redoes the translate step.
RIDER_SPEEDS = {
    # The speed a rider pushes towards, by kind of snow.
    "0x00026EF0": ("MEMF(esi + 0x2C)", "retricky_rider_speed(ecx + 0xC, MEMF(esi + 0x2C))"),
    # The highest speed, 100 to 120 km/h, depending on the boost bar.
    "0x00036990": ("loc_00036EA7: ;\n",
                   "loc_00036EA7: ;\n"
                   "    MEMF(esp + 0x14) = retricky_rider_speed(esi, MEMF(esp + 0x14));\n"),
    # The highest speed in the air, 120 km/h.
    "0x0003BF10": ("MEMF(0x188944)", "retricky_rider_speed(ecx, MEMF(0x188944))"),
}
RIDER_SPEED_FUNCTION = "float retricky_rider_speed(uint32_t rider, float speed);"

LOOP_CHECK = re.compile(r"RECOMP_BACK_EDGE\(0x[0-9A-F]+u\); ")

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


def header_changes_hash() -> str:
    return hashlib.sha256(json.dumps(HEADER_CHANGES).encode("utf-8")).hexdigest()


def rider_speeds_hash() -> str:
    return hashlib.sha256(json.dumps(RIDER_SPEEDS).encode("utf-8")).hexdigest()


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

    def starting(self, step: str) -> None:
        """Called before each step. build_game_code.py shows its progress here."""

    def lifter_module(self, module: str, *arguments) -> list:
        return [self.python(), "-m", f"tools.{module}", *[str(a) for a in arguments]]

    # ----- steps -----

    def fetch(self) -> None:
        self.fetch_lifter()
        self.set_up_python()

    def fetch_lifter(self) -> None:
        """Downloads the lifter if it is not there yet, and checks that it is the pinned one."""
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

    def set_up_python(self) -> None:
        """Makes a private Python environment with the disassembler the lifter needs."""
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
        self.change_header()
        self.remove_loop_checks()
        self.wrap_functions()
        self.redirect_rider_stat_reads()
        self.redirect_rider_speeds()
        self.write_summary()

    def change_header(self) -> None:
        """Makes HEADER_CHANGES in the header the lifter wrote."""
        path = self.output / HEADER_NAME
        text = path.read_bytes().replace(b"\r\n", b"\n").decode("utf-8")
        for original, replacement in HEADER_CHANGES:
            if text.count(original) != 1:
                raise LiftError(f"{path} does not have the text HEADER_CHANGES replaces:\n"
                                f"{original}")
            text = text.replace(original, replacement)
        path.write_bytes(text.encode("utf-8"))

    def remove_loop_checks(self) -> None:
        """Takes the loop checks out of the UNINTERRUPTED_FUNCTIONS."""
        def without_checks(address: str, function: str) -> str:
            function, removed = LOOP_CHECK.subn("", function)
            if removed == 0:
                raise LiftError(f"The function at {address} has no loop checks")
            return function

        self.change_functions(UNINTERRUPTED_FUNCTIONS, without_checks)

    def wrap_functions(self) -> None:
        """Puts a function that calls ReTricky in the place of the WRAPPED_FUNCTIONS."""
        def wrapped(address: str, function: str) -> str:
            name = f"sub_{int(address, 16):08X}"
            original = function.replace(f"void {name}(void)", f"static void original_{name}(void)", 1)
            return (f"\n{WRAPPED_FUNCTION_RUNNER}{original}\n}}\n\n"
                    f"void {name}(void)\n{{\n"
                    f"    retricky_run_wrapped_function({address}u, original_{name});")

        self.change_functions(WRAPPED_FUNCTIONS, wrapped)

    def redirect_rider_stat_reads(self) -> None:
        """Makes the RIDER_STAT_READS call ReTricky, which can answer with more."""
        def with_calls(address: str, function: str) -> str:
            if address == STAT_SHARE_FUNCTION:
                if function.count(STAT_SHARE_READ[0]) != 1:
                    raise LiftError(f"The function at {address} does not read a stat")
                return function.replace(*STAT_SHARE_READ)
            for place, limits in RIDER_STAT_READS[address].items():
                most = iter(limits)

                def call(read) -> str:
                    argument = f"{read['full'] or read['low']}, {next(most, None)}"
                    if read["register"]:
                        return f"{read['register']} = retricky_rider_stat({argument});"
                    return f"retricky_rider_stat({argument})"

                function, found = re.subn(RIDER_STAT_READ.format(place=place), call, function)
                if found != len(limits):
                    raise LiftError(f"The function at {address} reads the stat at {place} "
                                    f"{found} times, not {len(limits)}")
            return f"\n{RIDER_STAT_FUNCTION}{function}"

        self.change_functions([*RIDER_STAT_READS, STAT_SHARE_FUNCTION], with_calls)

    def redirect_rider_speeds(self) -> None:
        """Makes the RIDER_SPEEDS go through ReTricky, which can raise them."""
        def with_calls(address: str, function: str) -> str:
            original, replacement = RIDER_SPEEDS[address]
            if function.count(original) != 1:
                raise LiftError(f"The function at {address} does not have {original} once")
            return f"\n{RIDER_SPEED_FUNCTION}{function.replace(original, replacement)}"

        self.change_functions(RIDER_SPEEDS, with_calls)

    def change_functions(self, addresses, change) -> None:
        """Replaces each of these functions in the C files by what change(address,
        text of the function) returns."""
        missing = {f"\nvoid sub_{int(address, 16):08X}(void)\n{{": address
                   for address in addresses}

        for path in sorted(self.output.glob("*.c")):
            text = path.read_bytes().replace(b"\r\n", b"\n").decode("utf-8")
            found = [start for start in missing if start in text]
            for start in found:
                begin = text.index(start)
                end = text.index("\n}\n", begin)
                text = text[:begin] + change(missing.pop(start), text[begin:end]) + text[end:]

            if found:
                path.write_bytes(text.encode("utf-8"))

        if missing:
            raise LiftError(f"Functions to change not found in {self.output}: "
                            f"{', '.join(sorted(missing.values()))}")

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
            "header_changes": header_changes_hash(),
            "uninterrupted_functions": UNINTERRUPTED_FUNCTIONS,
            "wrapped_functions": WRAPPED_FUNCTIONS,
            "rider_stat_reads": RIDER_STAT_READS,
            "rider_speeds": rider_speeds_hash(),
            "capstone": CAPSTONE_VERSION,
            "python": platform.python_version(),
            "xbe_sha256": file_hash(self.xbe),
            "files": {p.name: file_hash(p) for p in generated},
        }
        (self.output / "lift.json").write_text(json.dumps(summary, indent=2) + "\n",
                                               encoding="utf-8")

    # ----- driver -----

    def translate_is_current(self) -> bool:
        """True if the C files were written with today's TRANSLATE_OPTIONS,
        REPLACED_FUNCTIONS, HEADER_CHANGES, UNINTERRUPTED_FUNCTIONS, WRAPPED_FUNCTIONS,
        RIDER_STAT_READS and RIDER_SPEEDS."""
        summary = self.output / "lift.json"
        if not summary.exists():
            return False
        recorded = json.loads(summary.read_text(encoding="utf-8"))
        return (recorded.get("translate_options", []) == TRANSLATE_OPTIONS
                and recorded.get("replaced_functions", {}) == REPLACED_FUNCTIONS
                and recorded.get("header_changes") == header_changes_hash()
                and recorded.get("uninterrupted_functions", {}) == UNINTERRUPTED_FUNCTIONS
                and recorded.get("wrapped_functions", {}) == WRAPPED_FUNCTIONS
                and recorded.get("rider_stat_reads", {}) == RIDER_STAT_READS
                and recorded.get("rider_speeds") == rider_speeds_hash())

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
            self.starting(step)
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
