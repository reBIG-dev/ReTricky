#!/usr/bin/env python3
"""Fails if the repository contains files that look like they came from the game disc.

ReTricky must never include game code, art, audio or video (docs/decisions.md, D-002).
This runs in CI on every push. Run it locally with:

    python tools/ci/check_no_game_data.py
"""

import subprocess
import sys
from pathlib import Path

# File types used by the SSX Tricky disc, plus disc images and video.
FORBIDDEN_EXTENSIONS = {
    ".iso", ".xiso", ".xbe", ".big", ".xsh", ".xss", ".cml", ".mpc",
    ".loc", ".ffn", ".xbx", ".bik", ".mxf", ".ssh", ".mpf",
}

# No source file in this project should be this large. Big files get a closer look.
MAX_FILE_SIZE_BYTES = 5 * 1024 * 1024


def tracked_files() -> list[Path]:
    output = subprocess.run(
        ["git", "ls-files", "-z"], check=True, capture_output=True
    ).stdout
    return [Path(name) for name in output.decode("utf-8").split("\0") if name]


def main() -> int:
    problems = []
    for path in tracked_files():
        if path.suffix.lower() in FORBIDDEN_EXTENSIONS:
            problems.append(f"{path}: file type {path.suffix} is not allowed in the repository")
        elif path.is_file() and path.stat().st_size > MAX_FILE_SIZE_BYTES:
            size_mb = path.stat().st_size / (1024 * 1024)
            problems.append(f"{path}: {size_mb:.1f} MB is over the {MAX_FILE_SIZE_BYTES // (1024 * 1024)} MB limit")

    if problems:
        print("Possible game data found in the repository:")
        for problem in problems:
            print(f"  {problem}")
        return 1

    print("No game data found.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
