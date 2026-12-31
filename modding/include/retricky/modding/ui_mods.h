// The camera presets and title screens inside UI mods. A mod from the Community page, or one the
// player unpacked, has a folder of its own in mods/ui/camera, mods/ui/title or mods/ui. What it
// holds is used from there, so that nobody has to move a file.
//
// The rules are in docs/game/mods.md, under "Camera presets and title screens in a UI mod".
#pragma once

#include <array>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace ui_mods {

// The folders in mods/ui that are not a mod each. The first two have mods in them.
inline constexpr std::array<std::string_view, 3> kOtherFolders = {"title", "camera", "letters"};

// Files by their place in mods/ui, such as "camera/my-cameras/mine.toml". So two mods can have
// files with the same name.
struct Files {
    std::vector<std::string> cameraPresets;
    std::vector<std::string> titlePictures;
};

// Those in the mods of this folder, which is mods/ui. Links that lead out of it are left alone.
Files findIn(const std::filesystem::path& ui);

// Whether the file or folder is really in there, and not a link to another place.
bool isInside(const std::filesystem::path& path, const std::filesystem::path& folder);

} // namespace ui_mods
