// Where ReTricky's own files are, and where the player's go.
//
// On Windows and Linux both are the folder ReTricky was unpacked to. A Mac app is one
// file to the player, and nothing in it may change once it is there: its own files are
// inside it, and the player's go into ReTricky's folder in Library, Application Support.
// Installed by RecompLauncher they go beside the app, in the folder it made for ReTricky.
#pragma once

#include <filesystem>

namespace retricky::input {

// ReTricky's own files: the launcher's screens, the icons, the installer.
std::filesystem::path programFolder();

// The player's files: game-data, user-data, mods, logs and the game's code.
std::filesystem::path playerFolder();

// Whether RecompLauncher started this program. It says so to the launcher, and the game
// hears it from the launcher.
bool startedByRecompLauncher();

// One of ReTricky's programs, "retricky" or "retricky-launcher" (with .exe on Windows).
std::filesystem::path programFile(const char* name);

// The Mac app whose files are in this folder, such as /Applications/ReTricky.app for
// /Applications/ReTricky.app/Contents/Resources. Empty if it is not in an app.
std::filesystem::path appAround(const std::filesystem::path& folder);

} // namespace retricky::input
