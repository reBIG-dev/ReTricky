// Finds the player's mods that are folders, for the Mods screen: maps, outfits, boards, music
// and UI mods. Anyone can have made one, and the player can have put anything there. So one
// that cannot be used is still found, with what is wrong with it.
#pragma once

#include "retricky/modding/mod_category.h"

#include <filesystem>
#include <string>
#include <vector>

namespace retricky::launcher {

struct FoundMod {
    std::string name;    // Of its folder or file, which tells mods apart.
    std::string title;   // Its folder's name, if it does not say.
    std::string details; // Such as "v1.2 by TeamTricky", or "".
    std::string picture; // Where it is in the mods folder, such as "maps/one/preview.png", or "".
    std::string problem; // Why it cannot be used, or "".
};

// What a folder says about the mod in it.
struct AboutFolder {
    std::string version; // Such as "v1.2", or "".
    std::string picture; // Its place in the folder: the one its texture.json names, or
                         // preview.png. "" if there is none.
};
AboutFolder aboutFolder(const std::filesystem::path& folder);

// Whether the folder has a texture.json that says which pictures of the game it is for.
bool namesPictures(const std::filesystem::path& folder);

// Those in the category's folder, sorted by title.
std::vector<FoundMod> findMods(const std::filesystem::path& mods, ModCategory category);

} // namespace retricky::launcher
