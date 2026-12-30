// The mods folder, where players put their own maps, pictures and music.
#pragma once

#include <filesystem>

namespace retricky::launcher {

// Makes the mods folder with a folder for each kind of mod, and a README that says
// what goes where. Also writes the camera presets that come with ReTricky, in
// ui/camera/ReTricky. What else is already there stays. If a folder cannot be made, there is
// just no such folder: ReTricky works without it.
void makeModFolders(const std::filesystem::path& mods);

} // namespace retricky::launcher
