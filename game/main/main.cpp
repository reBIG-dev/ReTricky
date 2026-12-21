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
//   --unlock-everything  Switch on the game's own Unlock everything cheat (for testing)
//   --aspect     The screen's shape, such as 16:9, 21:9 or 32:9 (default: 4:3, the game's own)
//   --hud-aspect The race HUD's shape, such as 16:9, or "full" for the whole screen
//                (default: 4:3, in the middle of the screen)
//   --no-sun-glare    Do not draw the sun's glare
//   --draw-distance  How far the camera sees: original (as on the Xbox), far (twice
//                    as far) or max (four times)
//   --field-of-view  The camera's field of view in percent of the game's own (75 to 150)
//   --hud-size   The race HUD's size in percent of the game's own (50 to 150)
//   --render-scale  How many pixels the game is drawn with, in percent of the window's
//                   (100 to 400; above 100 the picture is shrunk to fit, smoothing edges)
//   --borderless  Cover the whole screen without a border (Alt+Enter switches too)
//   --sharper-textures  Add 16x anisotropic filtering, so the ground stays sharp into the
//                       distance (default: textures read as the game asks, as on the Xbox)
//   --show-screen-edge  Also draw the menu pieces the game parks at the top and bottom
//                       edge between screens (a TV hides them)
//   --full-menus  Show the menus whole, filling in the border round their panels,
//                 instead of a little larger with that border off the screen as on a TV
//   --log-flat-draws  Log where the menus and HUD are drawn, once every 20 seconds
//                     and when a new screen shows
//
// The display options can also be set in the settings file, game.toml in the
// user-data folder, which is written with every option at its default the
// first time the game starts. Options given on the command line win over it.
//
// At this stage (milestone 1.4) the game stops at the first kernel function
// ReTricky does not implement yet, with a message naming it.

#include "game_cheats.h"
#include "game_window.h"

#include "retricky/core/build_info.h"
#include "retricky/core/crash_handler.h"
#include "retricky/core/guest_memory.h"
#include "retricky/core/log.h"
#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/kernel.h"
#include "retricky/kernel/xbe_loader.h"
#include "retricky/settings/game_settings.h"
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

// Defined in lifted_code_bridge.c.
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
    float aspectRatio = 4.0f / 3.0f; // Width divided by height.
    float hudAspectRatio = 4.0f / 3.0f;
    bool sunGlare = true;
    bool sharperTextures = false;
    float drawDistance = 1.0f;
    int fieldOfView = 100; // Percent of the game's own.
    int hudSize = 100;     // Percent of the game's own.
    int renderScale = 100; // Percent of the window's size.
    bool borderless = false;
    bool showScreenEdge = false;
    bool fullMenus = false;
    bool logFlatDraws = false;
};

// Reads a screen shape written as width:height, such as 16:9.
bool parseRatio(std::string_view text, float& ratio) {
    const std::optional<float> shape = settings::widthOverHeight(text);
    if (!shape) {
        return false;
    }
    ratio = *shape;
    return true;
}

// Reads a draw distance: original, far or max.
bool parseDrawDistance(std::string_view text, float& multiple) {
    if (text == "original") {
        multiple = 1.0f;
    } else if (text == "far") {
        multiple = 2.0f;
    } else if (text == "max") {
        multiple = 4.0f;
    } else {
        return false;
    }
    return true;
}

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
        } else if (argument == "--show-screen-edge") {
            options.showScreenEdge = true;
        } else if (argument == "--full-menus") {
            options.fullMenus = true;
        } else if (argument == "--no-sun-glare") {
            options.sunGlare = false;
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
        } else if (argument == "--borderless") {
            options.borderless = true;
        } else if (argument == "--sharper-textures") {
            options.sharperTextures = true;
        } else if (argument == "--log-flat-draws") {
            options.logFlatDraws = true;
        } else if (argument == "--aspect" && i + 1 < argc &&
                   parseRatio(argv[i + 1], options.aspectRatio)) {
            ++i;
        } else if (argument == "--hud-aspect" && i + 1 < argc &&
                   std::string_view(argv[i + 1]) == "full") {
            options.hudAspectRatio = 100.0f; // Wider than any screen: the whole width.
            ++i;
        } else if (argument == "--hud-aspect" && i + 1 < argc &&
                   parseRatio(argv[i + 1], options.hudAspectRatio)) {
            ++i;
        } else {
            std::fprintf(stderr, "Usage: retricky [--game-data <folder>] [--user-data <folder>] "
                                 "[--verbose] [--unlock-everything] [--aspect <width:height>] "
                                 "[--hud-aspect <width:height>|full] [--no-sun-glare] "
                                 "[--draw-distance original|far|max] "
                                 "[--field-of-view <75-150>] [--hud-size <50-150>] "
                                 "[--render-scale <100-400>] [--borderless] "
                                 "[--sharper-textures] [--show-screen-edge] [--full-menus] "
                                 "[--log-flat-draws]\n");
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
    if (values.hudAspect == "full") {
        options.hudAspectRatio = 100.0f; // Wider than any screen: the whole width.
    } else {
        parseRatio(values.hudAspect, options.hudAspectRatio);
    }
    options.fullMenus = !values.menusLikeTv;
    options.sunGlare = values.sunGlare;
    options.showScreenEdge = values.showScreenEdge;
    options.unlockEverything = values.unlockEverything;
    options.sharperTextures = values.sharperTextures;
    parseDrawDistance(values.drawDistance, options.drawDistance);
    // The settings library has already checked the ranges.
    options.fieldOfView = values.fieldOfView;
    options.hudSize = values.hudSize;
    options.renderScale = values.renderScale;
    options.borderless = values.windowMode == "borderless";
}

// Logs every display and game option the game goes by, from the settings
// file or the command line, so a log shows what each one was set to.
void logSettingsInUse(const Options& options) {
    auto onOff = [](bool on) { return on ? "on" : "off"; };
    char hudShape[32] = "whole screen";
    if (options.hudAspectRatio < 50.0f) { // 100 stands for the whole screen.
        std::snprintf(hudShape, sizeof(hudShape), "%.2f:1",
                      static_cast<double>(options.hudAspectRatio));
    }
    char line[512];
    std::snprintf(
        line, sizeof(line),
        "Settings in use: %s; screen shape %.2f:1; race HUD shape %s; race HUD size %d%%; "
        "menus %s; sun glare %s; sharper textures %s; draw distance %.0fx; field of view "
        "%d%%; render scale %d%%; screen edge pieces %s; unlock everything %s",
        options.borderless ? "borderless full screen" : "in a window",
        static_cast<double>(options.aspectRatio), hudShape, options.hudSize,
        options.fullMenus ? "whole" : "like a TV", onOff(options.sunGlare),
        onOff(options.sharperTextures), static_cast<double>(options.drawDistance),
        options.fieldOfView, options.renderScale, onOff(options.showScreenEdge),
        onOff(options.unlockEverything));
    core::logInfo("main", line);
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

int run(const Options& options) {
    const std::filesystem::path xbePath = options.gameData / "default.xbe";
    const xbe::XbeFile xbe(readFile(xbePath));
    core::logInfo("main", "Loaded " + xbePath.string() + ": " + xbe.certificate().titleName +
                              " (title " + xbe.titleIdText() + ")");

    core::GuestMemory memory;
    const kernel::LoadedImage image = kernel::loadXbe(xbe, memory);
    kernel::installKernel(memory, xbe);
    kernel::mountFolders(options.gameData, options.userData);
    game_window::setShaderCacheFolder(options.userData / "shader-cache");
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
    game_window::setSunGlare(options.sunGlare);
    game_window::setScreenEdgeHidden(!options.showScreenEdge);
    game_window::setMenusCroppedLikeTv(!options.fullMenus);
    if (!options.sunGlare) {
        core::logInfo("main", "The sun's glare is off");
    }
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
    game_window::setBorderlessFullScreen(options.borderless);
    if (options.sharperTextures) {
        game_window::setTextureFiltering(game_window::TextureFiltering::kSharper);
        core::logInfo("main", "Sharper textures: 16x anisotropic filtering");
    }
    game_window::setLogFlatDraws(options.logFlatDraws);
    if (options.unlockEverything) {
        game_cheats::setUnlockEverything(true);
        core::logInfo("main", "Unlock everything is on: every track, rider, outfit and board "
                              "can be picked (the save is not changed)");
    }
    logSettingsInUse(options);
    retricky_set_guest_layout(memory.hostBase(), image.codeStart, image.codeEnd);

    core::logInfo("main", "Starting the game at " + core::hex32(image.entryPoint));
    kernel::runGame(image.entryPoint);
    core::logInfo("main", "Every game thread has ended");
    return 0;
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
    core::openLogFile("logs/retricky.log");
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
        return run(options);
    } catch (const std::exception& error) {
        core::logError("main", error.what());
        return 1;
    }
}
