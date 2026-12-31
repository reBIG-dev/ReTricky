// The kinds of mods, each with a folder of its own in the mods folder.
#pragma once

#include <string_view>

enum class ModCategory {
    kMaps,
    kSkins,
    kBoards,
    kPacks, // Packages with several outfits and boards.
    kMusic,
    kUi,     // Pictures for the menus and the race HUD.
    kTitles, // Pictures for the title screen. Which one is on is in the settings.
    // Camera presets. Those that are on can be chosen in the settings, which say which one is used.
    kCameras,
};

constexpr ModCategory kModCategories[] = {
    ModCategory::kMaps,  ModCategory::kSkins, ModCategory::kBoards, ModCategory::kPacks,
    ModCategory::kMusic, ModCategory::kUi,    ModCategory::kTitles, ModCategory::kCameras};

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
    case ModCategory::kMusic:
        return "music";
    case ModCategory::kTitles:
        return "ui/title";
    case ModCategory::kCameras:
        return "ui/camera";
    case ModCategory::kUi:
        break;
    }
    return "ui";
}
