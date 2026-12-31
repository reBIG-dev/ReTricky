// The ReTricky game executable.
//
// Loads the game's default.xbe into guest memory, connects it to the runtime's
// kernel and starts the translated code at the game's entry point.
//
// Usage: retricky [--game-data <folder>] [--user-data <folder>] [--verbose]
//   --game-data  The folder rtinstall extracted the disc into (default: game-data)
//   --user-data  Where the game's hard disk lives (saves and cache) and where compiled
//                shaders are kept (default: user-data)
//   --verbose    Also log every kernel call and file opened
//
// Cheats
//   --unlock-everything  Switch on the game's own Unlock everything cheat (for testing)
//   --full-stats  The player's riders with their stats at their highest (only together
//                 with --unlock-everything); --broken-stats <65-500> gives them that many
//                 points
//   --always-tricky  The player's boost bar stays full and Tricky mode stays on
//   --always-boost  The player's boost bar stays full, without Tricky mode
//
// The window and the speed
//   --borderless  Cover the whole screen without a border (Alt+Enter switches too)
//   --render-scale  How many pixels the game is drawn with, in percent of the window's
//                   (75 to 200; above 100 the picture is shrunk to fit, smoothing edges)
//   --frame-rate  The most frames shown a second (30 to 240), or "unlimited". Above 60,
//                 pictures in between the game's own are shown
//   --no-steady-frame-rate  Keep the render scale even if the graphics card cannot keep up
//   --no-vsync   Show each frame the moment it is ready, even if that tears the picture
//
// The shape of the picture, the menus and the race HUD
//   --aspect     The screen's shape, such as 16:9, 21:9 or 32:9 (default: 4:3, the game's own)
//   --hud-aspect The race HUD's shape, such as 16:9, or "full" for the whole screen
//                (default: 4:3, in the middle of the screen)
//   --hud-size   The race HUD's size in percent of the game's own (50 to 150)
//   --full-menus  Show the menus whole, filling in the border round their panels,
//                 instead of a little larger with that border off the screen as on a TV.
//                 Your own menu pictures from user-data/pictures are not shown either
//   --show-screen-edge  Also draw the menu pieces the game parks at the top and bottom
//                       edge between screens (a TV hides them)
//
// The camera and the videos
//   --camera-preset <file>  Use the cameras from this file in mods/ui/camera
//                           (docs/game/camera-presets.md)
//   --field-of-view  The camera's field of view in percent of the game's own (75 to 150)
//   --draw-distance  How far the camera sees: original (as on the Xbox), far (twice
//                    as far) or max (four times)
//   --first-person  See races from the rider's eyes (the game's own view while a button
//                   is held; holding it then shows the view from behind)
//   --no-race-hud  Races without the race HUD
//   --no-hud-countdown, --no-hud-score, --no-hud-timer
//                  The race HUD without that part
//   --no-cinematic-bars  No black bars during the look at the course before a race
//   --skip-intro-videos  Go straight to the title screen
//
// Snow, sun, shadows and textures
//   --snow-look xbox|ps2  The Xbox's bumpy snow (default) or smooth snow as on the PS2
//   --weather xbox|ps2  The Xbox's thick fog where it snows (default) or clear weather
//                       as on the PS2
//   --snowfall chance|always|never  When it snows: by the game's small chance
//                                   (default), in every race, or never
//   --sun-glare xbox|ps2|off  The sun's glare as on the Xbox (default), as on the PS2 (half
//                             as strong), or none
//   --soft-shadows  Soften the edges of shadows; --shadow-softness <0-100> says how much
//   --sharper-textures  Add 16x anisotropic filtering, so the ground stays sharp into the
//                       distance (default: textures read as the game asks, as on the Xbox)
//
// Pictures of your own
//   --title-artwork off|retricky|<name>  The title screen as on the Xbox, with ReTricky's
//                                        artwork at the sides on wide screens, or a
//                                        picture in mods/ui/title
//   --save-title-template  Save title-template.png in user-data/title, to start a title
//                          picture of your own from, and close
//                          (docs/graphics/title-screen-picture.md)
//   --no-hd-text  Show the game's own letters in the menus and the race HUD, not
//                 ReTricky's or yours
//   --save-pictures  Save the pictures and letters of the menus and the race HUD in
//                    user-data/pictures/originals, to draw your own from, and close
//                    (docs/graphics/own-pictures.md)
//   --texture-pack <name>  Show the texture pack in this folder of mods/texturepacks
//                          (docs/graphics/hd-textures.md)
//
// Measuring and finding faults
//   --benchmark  Play into a race by itself, measure the speed with one setting after
//                another, write benchmark-report.txt and close (docs/game/benchmark.md)
//   --log-flat-draws  Log where the menus and HUD are drawn, once every 20 seconds
//                     and when a new screen shows
//   --log-scene-draws  Log every 3D draw (shaders, textures, blending) of one frame
//                      every 20 seconds and when a new screen shows
//
// The display options can also be set in the settings file, game.toml in the
// user-data folder, which is written with every option at its default the
// first time the game starts. Options given on the command line win over it.
//
// The game stops with a message if it calls a kernel function that ReTricky does
// not implement yet. The message names the function.

#include "always_boost.h"
#include "always_tricky.h"
#include "camera_presets.h"
#include "cheat_title.h"
#include "controller_pictures.h"
#include "controller_sheets.h"
#include "game_cheats.h"
#include "game_code.h"
#include "game_input.h"
#include "game_window.h"
#include "hd_textures.h"
#include "intro_videos.h"
#include "live_settings.h"
#include "now_playing.h"
#include "own_pictures.h"
#include "rider_stats.h"
#include "shoulder_grabs.h"
#include "title_filler.h"
#include "title_picture.h"

#include "retricky/core/build_info.h"
#include "retricky/core/crash_handler.h"
#include "retricky/core/guest_memory.h"
#include "retricky/core/log.h"
#include "retricky/input/button_icons.h"
#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/kernel.h"
#include "retricky/kernel/xbe_loader.h"
#include "retricky/modding/mod_choices.h"
#include "retricky/settings/game_settings.h"
#include "retricky/settings/players_files.h"
#include "retricky/xbe/xbe_file.h"

#include <charconv>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

// Defined in lifted_code_bridge.c, or in game_code_loader.cpp.
extern "C" {
void retricky_set_guest_layout(void* host_base, std::uint32_t code_start, std::uint32_t code_end);
void retricky_describe_cpu(char* text, std::size_t size);
}

using namespace retricky;

namespace {

struct Options {
    std::filesystem::path gameData = "game-data";
    std::filesystem::path userData = "user-data";
    bool verbose = false;

    bool unlockEverything = false;
    bool fullStats = false;                      // Only with unlockEverything.
    int brokenStats = settings::kBrokenStatsOff; // Only with fullStats.
    bool alwaysTricky = false;
    bool alwaysBoost = false;

    float aspectRatio = 4.0f / 3.0f; // Width divided by height.
    float hudAspectRatio = 4.0f / 3.0f;

    game_cheats::SunGlare sunGlare = game_cheats::SunGlare::kXbox;
    std::string titleArtwork; // As in GameSettings.
    bool saveTitleTemplate = false;
    bool savePictures = false;

    hud_parts::Shown raceHud;
    bool cinematicBars = true;
    bool sharperTextures = false;
    bool hdText = settings::GameSettings{}.hdText;
    std::string texturePack;  // Its name, or "" for none.
    std::string cameraPreset; // The name of its file, or "" for the game's own cameras.

    float drawDistance = 1.0f;
    int fieldOfView = 100; // Percent of the game's own.
    int hudSize = 100;     // Percent of the game's own.
    int renderScale = 100; // Percent of the window's size.
    int frameRate = settings::GameSettings{}.frameRate;
    bool steadyFrameRate = true;
    bool verticalSync = true;
    bool borderless = false;

    bool firstPerson = false;
    bool smoothSnow = false;
    bool clearWeather = false;
    game_cheats::Snowfall snowfall = game_cheats::Snowfall::kByChance;
    bool softShadows = false;
    int shadowSoftness = 50; // 0 to 100.

    bool showScreenEdge = false;
    bool fullMenus = false;

    bool benchmark = false;
    bool logFlatDraws = false;
    bool logSceneDraws = false;

    settings::Bindings keyboard{settings::Device::kKeyboard};
    settings::Bindings controller{settings::Device::kController};
    std::string controllerProfile;
    bool swapMenuBack = false;
    std::string cameraButton = "none";
    bool skipIntroVideos = false;
    bool discord = false;
};

// Reads a whole number from lowest to highest, such as a percentage.
bool parseNumber(std::string_view text, int lowest, int highest, int& number) {
    int value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc() || end != text.data() + text.size() || value < lowest ||
        value > highest) {
        return false;
    }
    number = value;
    return true;
}

bool parseFrameRate(std::string_view text, int& framesASecond) {
    if (text == "unlimited") {
        framesASecond = settings::kUnlimitedFrameRate;
        return true;
    }
    return parseNumber(text, settings::kLowestFrameRate, settings::kHighestFrameRate,
                       framesASecond);
}

// Returns false (after printing why) if the command line is not understood.
bool parseArguments(int argc, char** argv, Options& options) {
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (argument == "--game-data" && i + 1 < argc) {
            options.gameData = argv[++i];
        } else if (argument == "--user-data" && i + 1 < argc) {
            options.userData = argv[++i];
        } else if (argument == "--verbose") {
            options.verbose = true;
        } else if (argument == "--unlock-everything") {
            options.unlockEverything = true;
        } else if (argument == "--full-stats") {
            options.fullStats = true;
        } else if (argument == "--broken-stats" && i + 1 < argc &&
                   parseNumber(argv[i + 1], settings::kLowestBrokenStats,
                               settings::kHighestBrokenStats, options.brokenStats)) {
            ++i;
        } else if (argument == "--always-tricky") {
            options.alwaysTricky = true;
        } else if (argument == "--always-boost") {
            options.alwaysBoost = true;
        } else if (argument == "--skip-intro-videos") {
            options.skipIntroVideos = true;
        } else if (argument == "--show-screen-edge") {
            options.showScreenEdge = true;
        } else if (argument == "--full-menus") {
            options.fullMenus = true;
        } else if (argument == "--sun-glare" && i + 1 < argc &&
                   parseSunGlare(argv[i + 1], options.sunGlare)) {
            ++i;
        } else if (argument == "--title-artwork" && i + 1 < argc) {
            options.titleArtwork = argv[++i];
        } else if (argument == "--save-title-template") {
            options.saveTitleTemplate = true;
        } else if (argument == "--save-pictures") {
            options.savePictures = true;
        } else if (argument == "--no-race-hud") {
            options.raceHud.any = false;
        } else if (argument == "--no-hud-countdown") {
            options.raceHud.countdown = false;
        } else if (argument == "--no-hud-score") {
            options.raceHud.score = false;
        } else if (argument == "--no-hud-timer") {
            options.raceHud.timer = false;
        } else if (argument == "--no-cinematic-bars") {
            options.cinematicBars = false;
        } else if (argument == "--draw-distance" && i + 1 < argc &&
                   parseDrawDistance(argv[i + 1], options.drawDistance)) {
            ++i;
        } else if (argument == "--field-of-view" && i + 1 < argc &&
                   parseNumber(argv[i + 1], settings::kLowestFieldOfView,
                               settings::kHighestFieldOfView, options.fieldOfView)) {
            ++i;
        } else if (argument == "--hud-size" && i + 1 < argc &&
                   parseNumber(argv[i + 1], settings::kLowestHudSize, settings::kHighestHudSize,
                               options.hudSize)) {
            ++i;
        } else if (argument == "--render-scale" && i + 1 < argc &&
                   parseNumber(argv[i + 1], settings::kLowestRenderScale,
                               settings::kHighestRenderScale, options.renderScale)) {
            ++i;
        } else if (argument == "--frame-rate" && i + 1 < argc &&
                   parseFrameRate(argv[i + 1], options.frameRate)) {
            ++i;
        } else if (argument == "--no-steady-frame-rate") {
            options.steadyFrameRate = false;
        } else if (argument == "--no-vsync") {
            options.verticalSync = false;
        } else if (argument == "--borderless") {
            options.borderless = true;
        } else if (argument == "--first-person") {
            options.firstPerson = true;
        } else if (argument == "--snow-look" && i + 1 < argc &&
                   parseConsole(argv[i + 1], options.smoothSnow)) {
            ++i;
        } else if (argument == "--weather" && i + 1 < argc &&
                   parseConsole(argv[i + 1], options.clearWeather)) {
            ++i;
        } else if (argument == "--snowfall" && i + 1 < argc &&
                   parseSnowfall(argv[i + 1], options.snowfall)) {
            ++i;
        } else if (argument == "--soft-shadows") {
            options.softShadows = true;
        } else if (argument == "--shadow-softness" && i + 1 < argc &&
                   parseNumber(argv[i + 1], settings::kLowestShadowSoftness,
                               settings::kHighestShadowSoftness, options.shadowSoftness)) {
            ++i;
        } else if (argument == "--sharper-textures") {
            options.sharperTextures = true;
        } else if (argument == "--no-hd-text") {
            options.hdText = false;
        } else if (argument == "--texture-pack" && i + 1 < argc) {
            options.texturePack = argv[++i];
        } else if (argument == "--camera-preset" && i + 1 < argc) {
            options.cameraPreset = argv[++i];
        } else if (argument == "--benchmark") {
            options.benchmark = true;
        } else if (argument == "--log-flat-draws") {
            options.logFlatDraws = true;
        } else if (argument == "--log-scene-draws") {
            options.logSceneDraws = true;
        } else if (argument == "--aspect" && i + 1 < argc &&
                   parseRatio(argv[i + 1], options.aspectRatio)) {
            ++i;
        } else if (argument == "--hud-aspect" && i + 1 < argc &&
                   parseHudRatio(argv[i + 1], options.hudAspectRatio)) {
            ++i;
        } else {
            std::fprintf(stderr,
                         "Usage: retricky [--game-data <folder>] [--user-data <folder>] "
                         "[--verbose] [--unlock-everything] [--full-stats] [--broken-stats] "
                         "[--always-tricky] [--always-boost] [--aspect <width:height>] "
                         "[--hud-aspect <width:height>|full] [--sun-glare xbox|ps2|off] "
                         "[--title-artwork off|retricky|<picture>] "
                         "[--save-title-template] [--save-pictures] [--skip-intro-videos] "
                         "[--no-race-hud] [--no-hud-countdown] [--no-hud-score] [--no-hud-timer] "
                         "[--no-cinematic-bars] [--draw-distance "
                         "original|far|max] "
                         "[--field-of-view <75-150>] [--hud-size <50-150>] "
                         "[--render-scale <75-200>] [--frame-rate <30-240|unlimited>] "
                         "[--no-steady-frame-rate] [--no-vsync] [--borderless] [--first-person] "
                         "[--snow-look xbox|ps2] [--weather xbox|ps2] "
                         "[--snowfall chance|always|never] "
                         "[--soft-shadows] [--shadow-softness <0-100>] "
                         "[--no-hd-text] [--texture-pack <name>] "
                         "[--sharper-textures] [--show-screen-edge] [--full-menus] "
                         "[--benchmark] [--log-flat-draws] [--log-scene-draws]\n");
            return false;
        }
    }

    return true;
}

// Where the user-data folder is, before the rest of the command line is read
// (the settings file is in it).
void findUserData(int argc, char** argv, Options& options) {
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string_view(argv[i]) == "--user-data") {
            options.userData = argv[i + 1];
        }
    }
}

// Messages about the settings file, logged once the log is open.
std::vector<std::string> settingsMessages;

// Reads the settings file into the options, or writes it if there is none.
void readSettings(Options& options) {
    const std::filesystem::path path = settings::gameSettingsPath(options.userData);
    const settings::ReadResult result = settings::readGameSettings(path);
    if (!result.fileFound) {
        const bool written = settings::writeGameSettings(settings::GameSettings{}, path);
        settingsMessages.push_back(
            (written ? "Wrote the settings file " : "Could not write the settings file ") +
            path.string());
        return;
    }
    settingsMessages.push_back("Read the settings file " + path.string());
    settingsMessages.insert(settingsMessages.end(), result.messages.begin(), result.messages.end());

    const settings::GameSettings& values = result.settings;
    parseRatio(values.aspect, options.aspectRatio);
    parseHudRatio(values.hudAspect, options.hudAspectRatio);
    options.fullMenus = !values.newMenus;
    parseSunGlare(values.sunGlare, options.sunGlare);
    options.titleArtwork = values.titleArtwork;
    options.raceHud = hudPartsShown(values);
    options.cinematicBars = values.cinematicBars;
    options.showScreenEdge = values.showScreenEdge;
    options.unlockEverything = values.unlockEverything;
    options.fullStats = values.fullStats;
    options.brokenStats = values.brokenStats;
    options.alwaysTricky = values.alwaysTricky;
    options.alwaysBoost = values.alwaysBoost;
    options.sharperTextures = values.sharperTextures;
    options.hdText = values.hdText;
    options.texturePack = values.texturePack;
    options.cameraPreset = values.cameraPreset;
    parseDrawDistance(values.drawDistance, options.drawDistance);

    // The settings library has already checked the ranges.
    options.fieldOfView = values.fieldOfView;
    options.hudSize = values.hudSize;
    options.renderScale = values.renderScale;
    options.frameRate = values.frameRate;
    options.steadyFrameRate = values.steadyFrameRate;
    options.verticalSync = values.verticalSync;
    options.borderless = values.windowMode == "borderless";
    options.firstPerson = retricky::settings::usesFirstPerson(values);
    parseConsole(values.snowLook, options.smoothSnow);
    parseConsole(values.weather, options.clearWeather);
    parseSnowfall(values.snowfall, options.snowfall);
    options.softShadows = values.softShadows;
    options.shadowSoftness = values.shadowSoftness;
    options.keyboard = values.keyboard;
    options.controller = values.controller();
    options.controllerProfile = values.controllerProfile;
    options.swapMenuBack = values.swapMenuBack;
    options.cameraButton = values.cameraButton;
    options.skipIntroVideos = values.skipIntroVideos;
    options.discord = values.discord;
}

// Logs every display and game option the game goes by, from the settings
// file or the command line, so a log shows what each one was set to.
void logSettingsInUse(const Options& options) {
    auto onOff = [](bool on) { return on ? "on" : "off"; };
    auto snowfallName = [](game_cheats::Snowfall snowfall) {
        switch (snowfall) {
        case game_cheats::Snowfall::kAlways:
            return "always";
        case game_cheats::Snowfall::kNever:
            return "never";
        default:
            return "by chance";
        }
    };

    auto glareName = [](game_cheats::SunGlare glare) {
        switch (glare) {
        case game_cheats::SunGlare::kPs2:
            return "PS2";
        case game_cheats::SunGlare::kOff:
            return "off";
        default:
            return "Xbox";
        }
    };

    auto console = [](bool likePs2) { return likePs2 ? "PS2" : "Xbox"; };
    char hudShape[32] = "whole screen";
    if (options.hudAspectRatio < 50.0f) { // 100 stands for the whole screen.
        std::snprintf(hudShape, sizeof(hudShape), "%.2f:1",
                      static_cast<double>(options.hudAspectRatio));
    }

    const std::string frameRate =
        options.frameRate == settings::kUnlimitedFrameRate
            ? "no frame rate limit"
            : "at most " + std::to_string(options.frameRate) + " frames a second";

    const bool fullStats = options.unlockEverything && options.fullStats;
    std::string stats = fullStats ? "full" : "as saved";
    if (fullStats && options.brokenStats != settings::kBrokenStatsOff) {
        stats = "broken (" + std::to_string(options.brokenStats) + " points)";
    }

    char line[1280];
    std::snprintf(
        line, sizeof(line),
        "Settings in use: %s; screen shape %.2f:1; race HUD shape %s; race HUD size %d%%; "
        "race HUD %s (countdown %s, score %s, timer %s); "
        "menus %s; sun glare %s; sharper textures %s; "
        "HD text %s; texture pack %s; draw distance %.0fx; field of view %d%%; render scale %d%%; "
        "%s; "
        "steady frame rate %s; vsync %s; screen edge pieces %s; camera %s; camera preset %s; snow "
        "look %s; "
        "weather %s; snowfall %s; soft shadows %s (softness %d); title screen artwork %s; "
        "cinematic bars %s; unlock everything %s; stats %s; always TRICKY %s; always boost %s",
        options.borderless ? "borderless full screen" : "in a window",
        static_cast<double>(options.aspectRatio), hudShape, options.hudSize,
        onOff(options.raceHud.any), onOff(options.raceHud.countdown), onOff(options.raceHud.score),
        onOff(options.raceHud.timer), options.fullMenus ? "original" : "ReTricky",
        glareName(options.sunGlare), onOff(options.sharperTextures), onOff(options.hdText),
        options.texturePack.empty() ? "off" : options.texturePack.c_str(),
        static_cast<double>(options.drawDistance), options.fieldOfView, options.renderScale,
        frameRate.c_str(), onOff(options.steadyFrameRate), onOff(options.verticalSync),
        onOff(options.showScreenEdge), options.firstPerson ? "first person" : "third person",
        options.cameraPreset.empty() ? "none" : options.cameraPreset.c_str(),
        console(options.smoothSnow), console(options.clearWeather), snowfallName(options.snowfall),
        onOff(options.softShadows), options.shadowSoftness,
        options.titleArtwork.empty() ? "not chosen" : options.titleArtwork.c_str(),
        onOff(options.cinematicBars), onOff(options.unlockEverything), stats.c_str(),
        onOff(options.alwaysTricky), onOff(options.alwaysBoost));
    core::logInfo("main", line);
}

// Logs the controls the player has changed.
void logControlsInUse(const Options& options) {
    const settings::Bindings keys(settings::Device::kKeyboard);
    const settings::Bindings buttons = settings::Bindings(settings::Device::kController);
    std::string changed;

    for (const settings::ControlDescription& control : settings::describeControls()) {
        const std::string& key = options.keyboard[control.control];
        const std::string& button = options.controller[control.control];
        if (key != keys[control.control]) {
            changed += "; " + std::string(control.label) + " is key \"" + key + "\"";
        }

        if (button != buttons[control.control]) {
            changed += "; " + std::string(control.label) + " is button \"" + button + "\"";
        }
    }

    core::logInfo("main",
                  "Controller: " + std::string(settings::profileLabel(options.controllerProfile)));
    core::logInfo("main", changed.empty() ? "Controls: the defaults"
                                          : "Controls changed: " + changed.substr(2));
}

std::vector<char> readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error(
            "Could not open " + std::filesystem::absolute(path).string() +
            ". The game-data folder (extracted from your disc with `rtinstall extract`) must "
            "be next to retricky.exe, with default.xbe directly inside it.");
    }
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// Lists values near the top of the game's stack that point into the game's
// code. Most are return addresses, so together they show roughly which game
// functions were running.
void addLikelyReturnAddresses(const core::GuestMemory& memory, std::string& report) {
    constexpr std::uint32_t kCodeStart = 0x00011000; // Start of the game's code.
    constexpr std::uint32_t kCodeEnd = 0x001872E0;   // Start of its read-only data.
    constexpr std::uint32_t kWordsToScan = 128;

    RetrickyRegisters registers{};
    retricky_read_registers(&registers);
    report += "Code addresses on the game stack (newest first):\n ";
    int found = 0;
    for (std::uint32_t i = 0; i < kWordsToScan && found < 24; ++i) {
        const std::uint32_t address = registers.esp + 4 * i;
        if (!memory.isCommitted(address)) {
            break;
        }

        const std::uint32_t value = memory.read32(address);
        if (value >= kCodeStart && value < kCodeEnd) {
            char text[16];
            std::snprintf(text, sizeof(text), " %08X", value);
            report += text;
            ++found;
        }
    }

    report += "\n";
}

void addCpuDetails(std::string& report) {
    char text[1024];
    retricky_describe_cpu(text, sizeof(text));
    report += text;
    report += "\n";

    // Lets a host address in the report be turned back into a game address.
    if (const core::GuestMemory* memory = kernel::installedMemory()) {
        std::snprintf(text, sizeof(text), "Game memory starts at host address %p\n",
                      static_cast<const void*>(memory->hostBase()));
        report += text;
        addLikelyReturnAddresses(*memory, report);
    }
}

// Whose turn it is of the title pictures that the player has set in rotation. They only move
// on while they are shown.
std::string titlePictureInTurn(const Options& options) {
    mod_choices::Choices choices(mod_choices::choicesFile(options.userData));
    const std::vector<std::string> pictures =
        settings::titlePicturesIn(settings::titlePicturesFolder(options.userData));
    if (options.titleArtwork != settings::kTitleArtworkInRotation || options.benchmark) {
        return choices.rotation(ModCategory::kTitles, pictures).last;
    }

    const std::string picture = choices.startNext(ModCategory::kTitles, pictures);
    if (!picture.empty()) {
        core::logInfo("title", "In rotation, this time: " + picture);
    }
    return picture;
}

int run(const Options& options) {
    if (const std::string problem = game_code::load(); !problem.empty()) {
        throw std::runtime_error(problem);
    }
    const std::filesystem::path xbePath = options.gameData / "default.xbe";
    const xbe::XbeFile xbe(readFile(xbePath));
    core::logInfo("main", "Loaded " + xbePath.string() + ": " + xbe.certificate().titleName +
                              " (title " + xbe.titleIdText() + ")");

    core::GuestMemory memory;
    const kernel::LoadedImage image = kernel::loadXbe(xbe, memory);
    kernel::installKernel(memory, xbe);

    // The benchmark plays with a hard disk of its own, so that it neither
    // depends on nor changes the player's saves. It is empty each time: what
    // an earlier run saved could lead this one to another place in the game.
    const std::filesystem::path benchmarkDisk = options.userData / "benchmark";
    if (options.benchmark) {
        std::error_code ignored; // There may be none yet.
        std::filesystem::remove_all(benchmarkDisk, ignored);
    }

    kernel::mountFolders(options.gameData, options.benchmark ? benchmarkDisk : options.userData);
    if (options.benchmark) {
        const std::filesystem::path settingsFile = settings::gameSettingsPath(options.userData);
        game_window::runBenchmark(settings::readGameSettings(settingsFile).settings,
                                  "benchmark-report.txt");
    }

    game_window::setShaderCacheFolder(options.userData / "shader-cache");
    // ReTricky's letters come with the program, in its mods folder.
    const std::filesystem::path programFolder = retricky::input::iconsFolder().parent_path();
    own_pictures::setFolders(options.gameData, options.userData / "pictures",
                             programFolder / "mods" / "ui" / "letters" / "ReTricky");
    cheat_title::setGameData(options.gameData);
    hd_textures::setFolders(settings::texturePacksFolder(options.userData),
                            options.userData / "texture-cache");
    game_window::setAspectRatio(options.aspectRatio);

    if (options.aspectRatio > 4.0f / 3.0f + 0.01f) {
        char line[120];
        std::snprintf(line, sizeof(line),
                      "Wide screen: the 3D scene is drawn at %.2f:1, menus stay 4:3",
                      options.aspectRatio);
        core::logInfo("main", line);
    }

    game_window::setHudAspectRatio(options.hudAspectRatio);
    if (game_window::hudMove() > 0.0f) {
        char line[120];
        std::snprintf(line, sizeof(line),
                      "Race HUD: its left and right parts move out by %.0f game pixels",
                      static_cast<double>(game_window::hudMove()));
        core::logInfo("main", line);
    }

    game_cheats::setSunGlare(options.sunGlare);
    game_window::setTitleFiller(options.titleArtwork != settings::kTitleArtworkOff);
    hud_parts::setShown(options.raceHud);
    game_window::setCinematicBars(options.cinematicBars);
    game_window::setScreenEdgeHidden(!options.showScreenEdge);
    game_window::setMenusCroppedLikeTv(!options.fullMenus);
    game_window::setDrawDistance(options.drawDistance);

    if (options.drawDistance != 1.0f) {
        char line[80];
        std::snprintf(line, sizeof(line), "Draw distance: %.0f times the game's own",
                      static_cast<double>(options.drawDistance));
        core::logInfo("main", line);
    }

    game_window::setFieldOfView(static_cast<float>(options.fieldOfView) / 100.0f);
    game_window::setHudSize(static_cast<float>(options.hudSize) / 100.0f);
    game_window::setRenderScale(options.renderScale);
    game_window::setFrameRateLimit(options.frameRate == settings::kUnlimitedFrameRate
                                       ? game_window::kNoFrameRateLimit
                                       : options.frameRate);
    game_window::setSteadyFrameRate(options.steadyFrameRate);
    game_window::setVerticalSync(options.verticalSync);
    game_window::setBorderlessFullScreen(options.borderless);
    game_window::setFirstPerson(options.firstPerson);
    game_window::setSmoothSnow(options.smoothSnow);
    game_cheats::setClearWeather(options.clearWeather);
    game_cheats::setSnowfall(options.snowfall);
    game_window::setSoftShadows(options.softShadows, options.shadowSoftness);

    if (options.sharperTextures) {
        game_window::setTextureFiltering(game_window::TextureFiltering::kSharper);
        core::logInfo("main", "Sharper textures: 16x anisotropic filtering");
    }

    own_pictures::setShown(!options.fullMenus, options.hdText);
    hd_textures::setPack(options.texturePack);
    game_window::setHdTextures(!options.texturePack.empty());
    game_window::setSettingsMenuFiles(settings::gameSettingsPath(options.userData),
                                      options.userData / "screenshots", options.gameData);
    game_window::setLogFlatDraws(options.logFlatDraws);
    game_window::setLogSceneDraws(options.logSceneDraws);

    if (options.unlockEverything) {
        game_cheats::setUnlockEverything(true);
        core::logInfo("main", "Unlock everything is on: every track, rider, outfit and board "
                              "can be picked (the save is not changed)");
        rider_stats::setFullStats(options.fullStats);
        rider_stats::setBrokenStats(options.brokenStats);
    }

    always_tricky::setOn(options.alwaysTricky);
    always_boost::setOn(options.alwaysBoost);

    // The benchmark starts the same way for everyone.
    intro_videos::setSkipped(options.skipIntroVideos && !options.benchmark);
    now_playing::setFolder(options.userData);
    now_playing::setOn(options.discord);
    logSettingsInUse(options);
    logControlsInUse(options);
    game_input::setBindings(options.keyboard, options.controller);
    game_input::setMenuButtons(
        settings::menuButtons(options.controllerProfile, options.swapMenuBack));
    controller_pictures::setFolders(retricky::input::iconsFolder(), options.gameData);
    controller_pictures::setProfile(options.controllerProfile);
    controller_sheets::prepareFirstScreen(options.gameData);

    camera_presets::setFolder(settings::cameraPresetsFolder(options.userData));
    camera_presets::setPreset(options.cameraPreset);
    const auto cameraButton = settings::cameraButtonNamed(options.cameraButton);
    camera_presets::setChangeButton(cameraButton);
    shoulder_grabs::setModifierIsFree(cameraButton == settings::Control::kY);

    title_picture::setFolder(settings::titlePicturesFolder(options.userData));
    title_picture::setTurn(titlePictureInTurn(options));
    title_picture::setChoice(options.titleArtwork);
    title_filler::prepare(options.gameData);
    retricky_set_guest_layout(memory.hostBase(), image.codeStart, image.codeEnd);

    core::logInfo("main", "Starting the game at " + core::hex32(image.entryPoint));
    kernel::runGame(image.entryPoint);
    core::logInfo("main", "Every game thread has ended");
    return 0;
}

constexpr const char* kLogFile = "logs/retricky.log";

// The log of the run this many runs ago.
std::string earlierLogFile(int runsAgo) {
    return runsAgo == 1 ? "logs/retricky-previous.log"
                        : "logs/retricky-previous-" + std::to_string(runsAgo) + ".log";
}

// Keeps the logs of the last runs, which would otherwise be written over: when
// something went wrong, the game has often been started again before anyone
// looks.
void keepEarlierLogs() {
    constexpr int kLogsKept = 10;
    std::error_code ignored; // The first times, there are not as many yet.
    for (int runsAgo = kLogsKept; runsAgo > 1; --runsAgo) {
        std::filesystem::rename(earlierLogFile(runsAgo - 1), earlierLogFile(runsAgo), ignored);
    }
    std::filesystem::rename(kLogFile, earlierLogFile(1), ignored);
}

} // namespace

int main(int argc, char** argv) {
    Options options;
    findUserData(argc, argv, options);
    readSettings(options);
    if (!parseArguments(argc, argv, options)) {
        return 2;
    }

    // Logs and crash reports go into a "logs" folder in the current folder for
    // now. Later they move to the user's data folder (runtime/platform).
    keepEarlierLogs();
    core::openLogFile(kLogFile);
    core::installCrashHandler("logs", addCpuDetails);
    if (options.verbose) {
        core::setMinimumLogLevel(core::LogLevel::Debug);
    }
    core::logInfo("main", "ReTricky " + std::string(core::versionString()) + " (" +
                              std::string(core::platformName()) + " " +
                              std::string(core::architectureName()) + ", " +
                              core::compilerDescription() + ")");
    for (const std::string& message : settingsMessages) {
        core::logInfo("settings", message);
    }

    try {
        if (options.saveTitleTemplate) {
            const std::filesystem::path file = options.userData / "title" / "title-template.png";
            return title_filler::saveTemplate(options.gameData, file) ? 0 : 1;
        }
        if (options.savePictures) {
            return own_pictures::saveOriginals(options.gameData, options.userData / "pictures") ? 0
                                                                                                : 1;
        }
        return run(options);
    } catch (const std::exception& error) {
        core::logError("main", error.what());
        return 1;
    }
}
