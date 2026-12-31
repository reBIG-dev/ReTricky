// The files of the player's own that some settings choose from: texture packs,
// title pictures and camera presets. A setting only offers what is
// there, so the launcher and the menu in the game (F1) look again each time
// they are opened.
#pragma once

#include "retricky/settings/camera_presets.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace retricky::settings {

struct PlayersFiles {
    // The folders in mods/texturepacks that hold pictures ReTricky can use, by name.
    std::vector<std::string> texturePacks;

    // The title pictures, by name (titlePicturesOf).
    std::vector<std::string> titlePictures;

    // The camera presets that can be chosen, by name (cameraPresetsOf).
    std::vector<CameraPresetFile> cameraPresets;

    // Whether some title pictures are set to take turns (retricky/modding/mod_choices.h).
    bool hasTitleRotation = false;
};

// The mods folder is beside the user-data folder. In it are the texture packs and the
// title pictures.
std::filesystem::path modsFolder(const std::filesystem::path& userData);
std::filesystem::path texturePacksFolder(const std::filesystem::path& userData);
std::filesystem::path titlePicturesFolder(const std::filesystem::path& userData);

// Looks for all of them.
PlayersFiles findPlayersFiles(const std::filesystem::path& userData);

// The player's title pictures: the PNG files in mods/ui/title by their names, with
// titlescreen.png first, and then those in UI mods by their place in mods/ui, such as
// "my-mod/title/one.png" (retricky/modding/ui_mods.h).
std::vector<std::string> titlePicturesOf(const std::filesystem::path& userData);

// Where the one with this name is.
std::filesystem::path titlePictureFile(const std::filesystem::path& userData,
                                       const std::string& name);

// What to call it on screen. The only one in a mod goes by the name of the mod's folder, as
// many are called titlescreen.png.
std::string titlePictureLabel(const std::string& name, const std::vector<std::string>& pictures);

// The title picture to show for GameSettings::titleArtwork, given those there are.
// Nothing if it is ReTricky's artwork, or off. A picture that is no longer there
// counts as no choice, and so does kTitleArtworkInRotation: whose turn it is comes first.
std::optional<std::string> titlePictureFor(std::string_view titleArtwork,
                                           const std::vector<std::string>& pictures);

} // namespace retricky::settings
