#!/usr/bin/env python3
"""Fails if the repository contains files that look like they came from the game disc.

ReTricky must never include game code, art, audio or video (docs/decisions.md, D-002).
It also fails for a few pictures that were once included by accident and belong to
somebody else.
This runs in CI on every push. Run it locally with:

    python tools/ci/check_no_game_data.py
"""

import hashlib
import subprocess
import sys
from pathlib import Path

# File types used by the SSX Tricky disc, plus disc images and video.
FORBIDDEN_EXTENSIONS = {
    ".iso", ".xiso", ".xbe", ".big", ".xsh", ".xss", ".cml", ".mpc",
    ".loc", ".ffn", ".xbx", ".bik", ".mxf", ".ssh", ".mpf",
}

# Pictures that are not ReTricky's own, by name and by SHA-256, so that a renamed copy is
# found too. They may be in neither the repository nor a release.
REMOVED_PICTURES = {
    "ps_dpad_down.png": "9310decd75ff3bbcdfbf5300facc00ecfc17f16d4709186eceff67c73d18cda2",
    "ps_dpad_full.png": "750d34ca7e669e824abac75f1c80f7f96ce46eaf900f470bc84a673b4f19c812",
    "ps_dpad_left.png": "bd2c186ce98fb3f4ecde35f4be9ed50e16ab85d8da818092666d3485383ed2c0",
    "ps_dpad_right.png": "31b1f7b32a9e76ace045544d3f208931bda40042eefbdac3538dec63bbc32db1",
    "ps_dpad_up.png": "428ac684f39dd18c5f9e14737226f9c18bb5e9cb0264f5aeced6867c32dfe9e8",
}

# No source file in this project should be this large. Big files get a closer look.
MAX_FILE_SIZE_BYTES = 5 * 1024 * 1024


def tracked_files() -> list[Path]:
    output = subprocess.run(
        ["git", "ls-files", "-z"], check=True, capture_output=True
    ).stdout
    return [Path(name) for name in output.decode("utf-8").split("\0") if name]


def is_removed_picture(path: Path) -> bool:
    """Whether a file has the name or the content of one of REMOVED_PICTURES."""
    if path.name.lower() in REMOVED_PICTURES:
        return True
    return (path.suffix.lower() == ".png" and path.is_file()
            and hashlib.sha256(path.read_bytes()).hexdigest() in REMOVED_PICTURES.values())


def main() -> int:
    problems = []
    for path in tracked_files():
        if path.suffix.lower() in FORBIDDEN_EXTENSIONS:
            problems.append(f"{path}: file type {path.suffix} is not allowed in the repository")
        elif is_removed_picture(path):
            problems.append(f"{path}: this picture is not ReTricky's own and was removed for good")
        elif path.is_file() and path.stat().st_size > MAX_FILE_SIZE_BYTES:
            size_mb = path.stat().st_size / (1024 * 1024)
            problems.append(f"{path}: {size_mb:.1f} MB is over the {MAX_FILE_SIZE_BYTES // (1024 * 1024)} MB limit")

    if problems:
        print("Files that may not be in the repository:")
        for problem in problems:
            print(f"  {problem}")
        return 1

    print("No game data found.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
