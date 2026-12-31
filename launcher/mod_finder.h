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

// Those in the category's folder, sorted by title.
std::vector<FoundMod> findMods(const std::filesystem::path& mods, ModCategory category);

} // namespace retricky::launcher
