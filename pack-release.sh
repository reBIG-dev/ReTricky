#!/usr/bin/env bash
# Builds a ReTricky release for Linux and packs it into one zip to publish:
#   build/release/ReTricky-<version>-linux-x64.zip
#
# The zip holds nothing from the game disc: players build that part from their
# own disc image, in the launcher.
#
# Programs only run on a Linux as new as the one they were built on, or newer.
# So releases are built on Ubuntu 22.04, which .github/workflows/linux-release.yml
# does on GitHub. docs/building/releases.md lists the packages this needs.

set -euo pipefail
cd "$(dirname "$0")"

echo "[1/3] Configuring..."
cmake --preset linux-release

echo "[2/3] Building the programs..."
cmake --build --preset linux-release

echo "[3/3] Packing..."
python3 tools/release/pack_release.py --build build/linux-release
