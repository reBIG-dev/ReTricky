// The game's settings, kept in game.toml in the user-data folder.
//
// The game reads them when it starts; the launcher shows them and writes them
// back. Both go through this file, so the names, the defaults and the notes in
// the file are only written down once. See docs/game/settings.md.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace retricky::settings {

struct GameSettings {
    // "windowed", or "borderless": the whole screen, without a border.
    std::string windowMode = "windowed";
    // How sharp the picture is drawn, in percent of the window's size: 100
    // fits the window, 400 draws it four times as wide and tall and then
    // shrinks it (smoother edges, more work for the graphics card).
    int renderScale = 100;
    // The camera's field of view, in percent of the game's own (75 to 150).
    int fieldOfView = 100;
    // The race HUD's size, in percent of the game's own (50 to 150).
    int hudSize = 100;
    // The screen's shape, such as "4:3" (the game's own), "16:9" or "32:9".
    std::string aspect = "4:3";
    // The race HUD's shape, such as "4:3" or "16:9", or "full" for the whole
    // width of the screen.
    std::string hudAspect = "4:3";
    // Menus a little larger with the border round their panels off the
    // screen, as a TV showed them. Off: the menus whole, border filled in.
    bool menusLikeTv = true;
    // The sun's glare when looking towards the sun.
    bool sunGlare = true;
    // 16x anisotropic filtering: the ground stays sharp into the distance.
    // Off: the Xbox's own filtering.
    bool sharperTextures = false;
    // How far the camera sees: "original" (as on the Xbox), "far" (twice as
    // far) or "max" (four times).
    std::string drawDistance = "original";
    // Also draw the menu pieces the game parks at the top and bottom edge
    // between screens (a TV hid them).
    bool showScreenEdge = false;
    // Every track, rider, outfit and board can be picked (the save is not
    // changed).
    bool unlockEverything = false;

    // The whole settings file for these values, with a note on each one.
    std::string fileText() const;

    bool operator==(const GameSettings&) const = default;
};

// What reading the settings file found.
struct ReadResult {
    // The values read, with the defaults for anything missing or wrong.
    GameSettings settings;
    // False if the file could not be opened.
    bool fileFound = false;
    // Mistakes in the file, for the log.
    std::vector<std::string> messages;
};

// The settings file in a user-data folder.
std::filesystem::path gameSettingsPath(const std::filesystem::path& userData);

// Reads the settings file. Never fails: a missing file gives the defaults.
ReadResult readGameSettings(const std::filesystem::path& path);

// Reads settings from text (as in the file).
ReadResult gameSettingsFromText(std::string_view text);

// Writes the settings file, making its folder if needed. The file is written
// beside the old one first and then swapped in, so a crash never leaves half
// a file. Returns false if it could not be written.
bool writeGameSettings(const GameSettings& settings, const std::filesystem::path& path);

// The lowest and highest values of the number settings (inclusive).
inline constexpr int kLowestRenderScale = 100;
inline constexpr int kHighestRenderScale = 400;
inline constexpr int kLowestFieldOfView = 75;
inline constexpr int kHighestFieldOfView = 150;
inline constexpr int kLowestHudSize = 50;
inline constexpr int kHighestHudSize = 150;

// The width divided by the height of a shape written as "16:9". Nothing if the
// text is not a shape.
std::optional<float> widthOverHeight(std::string_view shape);

} // namespace retricky::settings
