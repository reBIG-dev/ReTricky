// The game's settings, kept in game.toml in the user-data folder.
//
// The game reads them when it starts; the launcher shows them and writes them
// back. Both go through this file, so the names, the defaults and the notes in
// the file are only written down once. See docs/game/settings.md.
#pragma once

#include "retricky/settings/controls.h"

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace retricky::settings {

// GameSettings::brokenStats for no broken stats.
inline constexpr int kBrokenStatsOff = 0;

// GameSettings::titleArtwork for the title screen as on the Xbox, for artwork painted
// around the game's own title picture, and for the player's own pictures taking turns
// (retricky/modding/mod_choices.h).
inline constexpr const char* kTitleArtworkOff = "off";
inline constexpr const char* kTitleArtworkReTricky = "retricky";
inline constexpr const char* kTitleArtworkInRotation = "rotation";

struct GameSettings {
    // "windowed", or "borderless": the whole screen, without a border.
    std::string windowMode = "windowed";

    // How sharp the picture is drawn, in percent of the window's size: 100
    // fits the window, less is softer and faster, and 200 draws it twice as
    // wide and tall and then shrinks it (smoother edges, more work for the
    // graphics card).
    int renderScale = 100;

    // The most frames shown a second: 30 to 240, or kUnlimitedFrameRate. The
    // game moves its world 60 times a second; above that, the game shows
    // pictures it works out in between.
    int frameRate = 60;

    // The render scale is lowered by itself while the graphics card cannot
    // keep up with the frame rate.
    bool steadyFrameRate = true;

    // Each frame shown whole, in step with the screen. Off: shown the moment
    // it is ready, which can tear.
    bool verticalSync = true;

    // The camera's field of view, in percent of the game's own (75 to 150).
    int fieldOfView = 100;

    // The race HUD's size, in percent of the game's own (50 to 150).
    int hudSize = 100;

    // The screen's shape, such as "4:3" (the game's own), "16:9" or "32:9".
    std::string aspect = "4:3";

    // The race HUD's shape, such as "4:3" or "16:9", or "full" for the whole
    // width of the screen.
    std::string hudAspect = "4:3";

    // Whether the race HUD is shown, and of its parts the numbers that count down to
    // the start, the score and the time. Without the race HUD none of them are.
    bool raceHud = true;
    bool hudCountdown = true;
    bool hudScore = true;
    bool hudTimer = true;

    // ReTricky's menus: a little larger, with the border round their panels off the
    // screen, as a TV showed them, and with the player's own pictures (in the race HUD
    // too) where there are any. Off: the game's menus and pictures, border filled in.
    bool newMenus = true;

    // The sun's glare when looking towards the sun: "xbox", "ps2" (half as
    // strong) or "off".
    std::string sunGlare = "xbox";

    // What the title screen shows: kTitleArtworkOff, kTitleArtworkReTricky (artwork
    // that fills the black around the game's picture on wide screens),
    // kTitleArtworkInRotation, or a picture of the player's own: its name in mods/ui/title, or its
    // place in mods/ui if it is in a mod. Empty while the player has not chosen: a picture of
    // their own if there is one, or else ReTricky's artwork (see players_files.h).
    std::string titleArtwork;

    // The black bars that close in above and below the picture during the
    // look at the course before a race.
    bool cinematicBars = true;

    // 16x anisotropic filtering: the ground stays sharp into the distance.
    // Off: the Xbox's own filtering.
    bool sharperTextures = false;

    // The number of pictures shown a second, in the window's corner.
    bool showFrameRate = false;

    // How far the camera sees: "original" (as on the Xbox), "far" (twice as
    // far) or "max" (four times).
    std::string drawDistance = "original";

    // Also draw the menu pieces the game parks at the top and bottom edge
    // between screens (a TV hid them).
    bool showScreenEdge = false;

    // Shadows with soft edges. Off: hard edges, as on the Xbox.
    bool softShadows = false;

    // How soft the soft shadows are, 0 to 100 (only used with softShadows).
    int shadowSoftness = 50;

    // "xbox": the Xbox's grainy snow. "ps2": smoother snow, as on the PS2.
    std::string snowLook = "xbox";

    // "xbox": thick fog when it snows. "ps2": clearer skies, as on the PS2.
    std::string weather = "xbox";

    // When it snows during a race: "chance" (the game's own small chance),
    // "always" or "never".
    std::string snowfall = "chance";

    // Smooths the light baked into the snow and slopes.
    bool lightmapSmoothing = false;

    // ReTricky's letters, or the player's own, in the menus and the race HUD. Off:
    // the game's.
    bool hdText = true;

    // The texture pack to show: the name of a folder in mods/texturepacks. Empty:
    // the game's own textures.
    std::string texturePack;

    // Every track, rider, outfit and board can be picked (the save is not
    // changed).
    bool unlockEverything = false;

    // Your rider's stats at the rider's own highest, and past it: 65 to 500
    // stat points, or 0 for off. Both need unlockEverything: see usesFullStats and
    // brokenStatsInUse.
    bool fullStats = false;
    int brokenStats = kBrokenStatsOff;

    // All six TRICKY letters lit: your boost bar stays full and Tricky mode on.
    bool alwaysTricky = false;

    // Your boost bar never runs out. Tricky mode and its letters stay as they are.
    bool alwaysBoost = false;

    // "third": the camera behind the rider, as in the game. "first": from the
    // rider's eyes.
    std::string camera = "third";

    // The camera preset for races: the name of a file in mods/ui/camera, or its place in
    // mods/ui if it is in a mod. Empty: the game's own cameras.
    std::string cameraPreset;

    // The key for each of the Xbox controller's buttons.
    Bindings keyboard{Device::kKeyboard};

    // The controller the player has: one of controllerProfiles(). Its buttons
    // are shown, and its bindings are used.
    std::string controllerProfile = "xbox";

    // In the game's menus, the button that goes back trades places with another one:
    // Triangle with Circle on the PS2's controller, B with Y on the others.
    bool swapMenuBack = false;

    // The button that goes to the next camera in a race: the name of one of
    // kCameraButtons, or "none".
    std::string cameraButton = "none";

    // Goes straight to the title screen when the game starts.
    bool skipIntroVideos = false;

    // Shows on Discord which track, event and rider the player is playing. Off until the
    // player chooses it, as others can see it.
    bool discord = false;

    // The controller button for each of the Xbox controller's, for every
    // profile, in the order of controllerProfiles().
    std::array<Bindings, kProfileCount> controllers = defaultControllers();

    // The chosen profile's buttons. Every connected controller uses them.
    Bindings& controller() {
        return controllers[profileNumber(controllerProfile)];
    }
    const Bindings& controller() const {
        return controllers[profileNumber(controllerProfile)];
    }

    static std::array<Bindings, kProfileCount> defaultControllers();

    // The whole settings file for these values, with a note on each one.
    std::string fileText() const;

    bool operator==(const GameSettings&) const = default;
};

// The first person view is set aside until it works well. Until then the game
// stays in third person, whatever the settings file says, and the launcher and
// the F1 menu leave out Camera view.
constexpr bool kFirstPersonReady = false;

inline bool usesFirstPerson(const GameSettings& settings) {
    return kFirstPersonReady && settings.camera == "first";
}

// Full stats only count together with unlock everything, and broken stats only
// together with full stats.
inline bool usesFullStats(const GameSettings& settings) {
    return settings.unlockEverything && settings.fullStats;
}
inline int brokenStatsInUse(const GameSettings& settings) {
    return usesFullStats(settings) ? settings.brokenStats : kBrokenStatsOff;
}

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

// The folders a player may want to look in.
enum class Folder { kScreenshots, kSavedGames, kLogs };

// Where one of them is, for the user-data folder in use.
std::filesystem::path folderPath(Folder folder, const std::filesystem::path& userData);

// Reads the settings file. Never fails: a missing file gives the defaults.
ReadResult readGameSettings(const std::filesystem::path& path);

// Reads settings from text (as in the file).
ReadResult gameSettingsFromText(std::string_view text);

// Writes the settings file, making its folder if needed. The file is written
// beside the old one first and then swapped in, so a crash never leaves half
// a file. Returns false if it could not be written.
bool writeGameSettings(const GameSettings& settings, const std::filesystem::path& path);

// The lowest and highest values of the number settings (inclusive).
inline constexpr int kLowestRenderScale = 75;
inline constexpr int kHighestRenderScale = 200;
inline constexpr int kLowestFrameRate = 30;
inline constexpr int kHighestFrameRate = 240;
inline constexpr int kUnlimitedFrameRate = 0;
inline constexpr int kLowestFieldOfView = 75;
inline constexpr int kHighestFieldOfView = 150;
inline constexpr int kLowestHudSize = 50;
inline constexpr int kHighestHudSize = 150;
inline constexpr int kLowestShadowSoftness = 0;
inline constexpr int kHighestShadowSoftness = 100;
// Unlock broken stats, when it is on (see kBrokenStatsOff), in stat points as
// the game's bars show them. 50 is the most the game itself can count.
inline constexpr int kLowestBrokenStats = 65;
inline constexpr int kHighestBrokenStats = 500;

// Whether a text can be the name of a file or folder, and be kept in the settings
// file. A name with a folder in it is not one.
bool isFileName(std::string_view text);

// Whether a text can be a file in a UI mod: such names with "/" between them, as in
// "my-mod/camera/mine.toml". It cannot lead out of the mods. A name alone counts too.
bool isFileInMods(std::string_view text);

// The width divided by the height of a shape written as "16:9". Nothing if the
// text is not a shape.
std::optional<float> widthOverHeight(std::string_view shape);

} // namespace retricky::settings
