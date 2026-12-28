// The kinds of mods, each with a folder of its own in the mods folder.
#pragma once

#include <string_view>

enum class ModCategory {
    kMaps,
    kSkins,
    kBoards,
    kPacks, // Packages with several outfits and boards.
    kUi,    // Pictures for the menus and the race HUD.
};

constexpr ModCategory kModCategories[] = {ModCategory::kMaps, ModCategory::kSkins,
                                          ModCategory::kBoards, ModCategory::kPacks,
                                          ModCategory::kUi};

// The name of its folder in the mods folder.
constexpr std::string_view modFolderName(ModCategory category) {
    switch (category) {
    case ModCategory::kMaps:
        return "maps";
    case ModCategory::kSkins:
        return "skins";
    case ModCategory::kBoards:
        return "boards";
    case ModCategory::kPacks:
        return "packs";
    case ModCategory::kUi:
        break;
    }
    return "ui";
}
