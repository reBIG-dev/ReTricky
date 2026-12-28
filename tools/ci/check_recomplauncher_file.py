#!/usr/bin/env python3
"""Checks recomplauncher.json, which tells RecompLauncher how to set ReTricky up.

RecompLauncher skips a file it cannot read as a whole, so a small mistake would leave
players without it. This knows the parts ReTricky uses. A new part is added here too,
after checking the file against https://recomplauncher.com/schema/recomplauncher.json.

    python tools/ci/check_recomplauncher_file.py
"""

import json
import sys
from pathlib import Path

FILE_NAME = "recomplauncher.json"
KNOWN_PARTS = {"$schema", "format", "name", "repo", "inputs", "prepare", "start", "saves",
               "folders", "actions", "handles_discord_presence", "system"}
NEEDED_PARTS = {"format", "repo", "inputs", "prepare", "start", "saves"}
# Of Windows, Linux and Macs: RecompLauncher starts the first one that is there.
PROGRAMS = ["retricky-launcher.exe", "retricky-launcher", "ReTricky.app"]


def places(value) -> list:
    """Every text in the file that is a place on the player's PC."""
    if isinstance(value, dict):
        value = list(value.values())
    if isinstance(value, list):
        return [place for part in value for place in places(part)]
    return [value] if isinstance(value, str) and value.startswith("{") else []


def problems_of(path: Path) -> list:
    """What is wrong with the file, or an empty list."""
    try:
        content = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        return [f"{FILE_NAME} cannot be read: {error}"]
    if not isinstance(content, dict):
        return [f"{FILE_NAME} is not an object"]

    problems = [f'{FILE_NAME} has no "{part}"' for part in sorted(NEEDED_PARTS - content.keys())]
    problems += [f'{FILE_NAME}: "{part}" is not known here'
                 for part in sorted(content.keys() - KNOWN_PARTS)]
    if problems:
        return problems

    if content["format"] != 1:
        problems.append(f'{FILE_NAME}: "format" must be 1')
    if content["repo"] != "reBIG-dev/ReTricky":
        problems.append(f"{FILE_NAME} is for another project")
    for part in ("prepare", "start"):
        if content[part].get("program") != PROGRAMS:
            problems.append(f'{FILE_NAME}: "{part}" must start {" or ".join(PROGRAMS)}')
    problems += [f"{FILE_NAME}: {place} is outside ReTricky's folder" for place in places(content)
                 if not place.startswith("{install}/") or ".." in place]
    return problems


def main() -> int:
    problems = problems_of(Path(__file__).resolve().parents[2] / FILE_NAME)
    print("\n".join(problems) if problems else f"{FILE_NAME} is right.")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
