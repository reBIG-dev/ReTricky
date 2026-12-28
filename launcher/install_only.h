// Installs the game without the launcher's window, for programs that set ReTricky up for
// the player, such as RecompLauncher (recomplauncher.json, docs/building/releases.md).
//
// It does the same as Insert Disk: DiskImporter copies the files, GameBuilder builds the
// game's code. What is done already is not done again, so it can run after every update.
#pragma once

#include <filesystem>
#include <ostream>

namespace retricky::launcher {

// folder: the player's files. programFolder: ReTricky's own files, with the "installer"
// folder. image: the player's disc image. It may be empty when the disc's files are there
// already.
//
// Writes lines for the program that started it, as RecompLauncher's guide describes them:
//   progress <0 to 1> <what it is doing>
//   wrong-input game <why this disc image cannot be used>
// Returns the program's exit code: 0 if the game is installed. If not, the last line says why.
int installOnly(const std::filesystem::path& folder, const std::filesystem::path& programFolder,
                const std::filesystem::path& image, std::ostream& output);

} // namespace retricky::launcher
