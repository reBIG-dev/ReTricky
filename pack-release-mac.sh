#!/usr/bin/env bash
# Builds a ReTricky release for Macs and packs it into one zip to publish:
#   build/release/ReTricky-<version>-macos.zip
#
# The zip holds nothing from the game disc: players build that part from their
# own disc image, in the launcher.
#
# The programs run on Apple silicon and Intel, from macOS 13. This needs Xcode's
# command line tools, CMake 3.24 and Ninja. .github/workflows/mac-release.yml runs it
# on GitHub, for those without a Mac.

set -euo pipefail
cd "$(dirname "$0")"

echo "[1/3] Configuring..."
cmake --preset macos-release

echo "[2/3] Building the programs..."
cmake --build --preset macos-release

echo "[3/3] Packing..."
python3 tools/release/pack_release.py --build build/macos-release
