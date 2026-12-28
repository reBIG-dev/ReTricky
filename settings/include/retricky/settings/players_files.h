// The files of the player's own that some settings choose from: texture packs,
// title pictures and pictures for the menus. A setting only offers what is
// there, so the launcher and the menu in the game (F1) look again each time
// they are opened.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace retricky::settings {

struct PlayersFiles {
    // The folders in mods/texturepacks that hold pictures ReTricky can use, by name.
    std::vector<std::string> texturePacks;

    // The PNG files in mods/ui/title, by name. titlescreen.png comes first.
    std::vector<std::string> titlePictures;
};

// The mods folder is beside the user-data folder. In it are the texture packs, the maps,
// the title pictures and the custom textures.
std::filesystem::path modsFolder(const std::filesystem::path& userData);
std::filesystem::path texturePacksFolder(const std::filesystem::path& userData);
std::filesystem::path mapsFolder(const std::filesystem::path& userData);
std::filesystem::path titlePicturesFolder(const std::filesystem::path& userData);

// Looks for all of them.
PlayersFiles findPlayersFiles(const std::filesystem::path& userData);

// The PNG files in a folder, by name, with titlescreen.png first.
std::vector<std::string> titlePicturesIn(const std::filesystem::path& folder);

// The title picture to show for GameSettings::titleArtwork, given those there are.
// Nothing if it is ReTricky's artwork, or off. A picture that is no longer there
// counts as no choice.
std::optional<std::string> titlePictureFor(std::string_view titleArtwork,
                                           const std::vector<std::string>& pictures);

} // namespace retricky::settings
