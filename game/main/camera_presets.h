// Other cameras for races, from a file in mods/ui/camera (see
// retricky/settings/camera_presets.h and docs/game/camera-presets.md).
//
// The game keeps the numbers of each of its cameras in its memory, by name. Just before
// it works out where a player's camera is, the numbers of the preset's camera take the
// place of the game's own. The option "1P Camera" goes through the preset's cameras, and
// shows their names.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace camera_presets {

// The folder with the presets. Call before the game starts.
void setFolder(const std::filesystem::path& folder);

// The preset to use: the name of its file, or "" for the game's own cameras. Can be
// changed at any time, also during a race. A file that cannot be used counts as "".
void setPreset(const std::string& file);

// Called at the end of every frame, on the game's thread: after a change of preset, brings
// the view of every player up to date, also while the game is paused.
void showChange();

// Called every frame for each player's camera, with its address in the game: goes to the
// preset's first camera if the preset does not have the one that was chosen.
void checkCamera(std::uint32_t camera);

} // namespace camera_presets
