// Puts the files of an update over ReTricky's own (see updater.h).
//
// A file that is replaced is kept beside the new one, with ".before-update" added to
// its name, because Windows can rename a running program but not delete it. They are
// put back if the update fails, and deleted the next time the launcher opens.
//
// On a Mac all of ReTricky's own files are in one app, and that is replaced instead
// (update_files_mac.cpp).
#pragma once

#include <filesystem>
#include <string>

namespace retricky::launcher {

// The launcher's own file name on this system; on a Mac, the app's.
extern const char* const kLauncherProgram;

// Moves every file of `update` to the same place in `folder`. The player's own
// folders (game-data, user-data and logs) are never touched. The launcher itself
// comes last: if the PC stops halfway, the old launcher is still there and offers
// the update again.
//
// Returns "" if all went well. Otherwise says what went wrong, and `folder` is as
// it was.
std::string putUpdateInPlace(const std::filesystem::path& update,
                             const std::filesystem::path& folder);

// Whether this is the first start after an update: the launcher it replaced is
// still there.
bool wasJustUpdated(const std::filesystem::path& folder);

// Deletes the files an update replaced. Returns false if some are still in use.
bool removeReplacedFiles(const std::filesystem::path& folder);

} // namespace retricky::launcher
