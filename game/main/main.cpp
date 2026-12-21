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
#include "retricky/core/settings_file.h"
#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/kernel.h"
#include "retricky/kernel/xbe_loader.h"
#include "retricky/xbe/xbe_file.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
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
    bool showScreenEdge = false;
    bool fullMenus = false;
    bool logFlatDraws = false;
};

// Reads a screen shape written as width:height, such as 16:9.
bool parseRatio(std::string_view text, float& ratio) {
    float width = 0;
    float height = 0;
    const std::string copy(text);
    if (std::sscanf(copy.c_str(), "%f:%f", &width, &height) != 2 || width <= 0 || height <= 0) {
        return false;
    }
    ratio = width / height;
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
                                 "[--show-screen-edge] [--full-menus] [--log-flat-draws]\n");
            return false;
        }
    }
    return true;
}

// The settings file written when there is none, with every option at its
// default and a note on what it does.
constexpr const char* kDefaultSettings =
    R"(# ReTricky's settings. Options given on the command line win over these.

[display]
# The screen's shape, such as "4:3" (the game's own), "16:9", "21:9" or "32:9".
aspect = "4:3"
# The race HUD's shape, such as "4:3" (in the middle of the screen), "16:9",
# or "full" (out to the edges of the screen).
hud_aspect = "4:3"
# "tv": the menus a little larger, with the border round their panels off the
# screen, as a TV showed them. "full": the menus whole, border filled in.
menus = "tv"
# The sun's glare when looking towards the sun.
sun_glare = true
# Also draw the menu pieces the game parks at the top and bottom edge
# between screens (a TV hid them).
show_screen_edge = false

[game]
# Every track, rider, outfit and board can be picked (the save is not changed).
unlock_everything = false
)";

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
    const std::filesystem::path path = options.userData / "game.toml";
    const std::optional<core::SettingsFile> file = core::SettingsFile::read(path);
    if (!file) {
        std::error_code error;
        std::filesystem::create_directories(options.userData, error);
        std::ofstream out(path, std::ios::binary);
        out << kDefaultSettings;
        settingsMessages.push_back(out ? "Wrote the settings file " + path.string()
                                       : "Could not write the settings file " + path.string());
        return;
    }
    settingsMessages.push_back("Read the settings file " + path.string());

    auto readRatio = [&](const char* name, float& value, bool fullAllowed) {
        const std::optional<std::string> text = file->text(name);
        if (!text) {
            return;
        }
        if (fullAllowed && *text == "full") {
            value = 100.0f; // Wider than any screen: the whole width.
        } else if (!parseRatio(*text, value)) {
            settingsMessages.push_back(std::string(name) + " should be a shape such as \"16:9\"");
        }
    };
    readRatio("display.aspect", options.aspectRatio, false);
    readRatio("display.hud_aspect", options.hudAspectRatio, true);
    if (const std::optional<std::string> menus = file->text("display.menus")) {
        if (*menus == "tv" || *menus == "full") {
            options.fullMenus = *menus == "full";
        } else {
            settingsMessages.push_back("display.menus should be \"tv\" or \"full\"");
        }
    }
    options.sunGlare = file->yesOrNo("display.sun_glare").value_or(options.sunGlare);
    options.showScreenEdge =
        file->yesOrNo("display.show_screen_edge").value_or(options.showScreenEdge);
    options.unlockEverything =
        file->yesOrNo("game.unlock_everything").value_or(options.unlockEverything);

    const std::vector<std::string> known = {
        "display.aspect",    "display.hud_aspect",       "display.menus",
        "display.sun_glare", "display.show_screen_edge", "game.unlock_everything"};
    for (const std::string& name : file->names()) {
        if (std::find(known.begin(), known.end(), name) == known.end()) {
            settingsMessages.push_back("Unknown setting " + name + " (ignored)");
        }
    }
    for (const std::string& problem : file->problems()) {
        settingsMessages.push_back("In the settings file, " + problem);
    }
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
    game_window::setLogFlatDraws(options.logFlatDraws);
    if (options.unlockEverything) {
        game_cheats::setUnlockEverything(true);
        core::logInfo("main", "Unlock everything is on: every track, rider, outfit and board "
                              "can be picked (the save is not changed)");
    }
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
