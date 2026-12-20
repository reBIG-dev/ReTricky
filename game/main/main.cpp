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
#include "retricky/xbe/xbe_file.h"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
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
};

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
        } else {
            std::fprintf(stderr, "Usage: retricky [--game-data <folder>] [--user-data <folder>] "
                                 "[--verbose] [--unlock-everything]\n");
            return false;
        }
    }
    return true;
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

    try {
        return run(options);
    } catch (const std::exception& error) {
        core::logError("main", error.what());
        return 1;
    }
}
