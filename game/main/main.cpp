// The ReTricky game executable.
//
// Loads the game's default.xbe into guest memory, connects it to the runtime's
// kernel and starts the translated code at the game's entry point.
//
// Usage: retricky [--game-data <folder>] [--verbose]
//   --game-data  The folder rtinstall extracted the disc into (default: game-data)
//   --verbose    Also log every kernel call
//
// At this stage (milestone 1.4) the game stops at the first kernel function
// ReTricky does not implement yet, with a message naming it.

#include "retricky/core/build_info.h"
#include "retricky/core/crash_handler.h"
#include "retricky/core/guest_memory.h"
#include "retricky/core/log.h"
#include "retricky/kernel/guest_layout.h"
#include "retricky/kernel/kernel.h"
#include "retricky/kernel/xbe_loader.h"
#include "retricky/xbe/xbe_file.h"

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
int retricky_run_guest_function(std::uint32_t address, std::uint32_t stack_top,
                                std::uint32_t fs_base);
void retricky_describe_cpu(char* text, std::size_t size);
}

using namespace retricky;

namespace {

struct Options {
    std::filesystem::path gameData = "game-data";
    bool verbose = false;
};

// Returns false (after printing why) if the command line is not understood.
bool parseArguments(int argc, char** argv, Options& options) {
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (argument == "--game-data" && i + 1 < argc) {
            options.gameData = argv[++i];
        } else if (argument == "--verbose") {
            options.verbose = true;
        } else {
            std::fprintf(stderr, "Usage: retricky [--game-data <folder>] [--verbose]\n");
            return false;
        }
    }
    return true;
}

std::vector<char> readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Could not open " + path.string() +
                                 ". Run `rtinstall extract` first (see docs/building).");
    }
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void addCpuDetails(std::string& report) {
    char text[1024];
    retricky_describe_cpu(text, sizeof(text));
    report += text;
    report += "\n";
}

// The processor control block the game's fs register points to. Only the
// fields needed so far are filled in; the rest stay zero.
void setUpProcessorControlBlock(core::GuestMemory& memory) {
    const std::uint32_t block = kernel::kProcessorControlBlockAddress;
    memory.write32(block + 0x00, 0xFFFFFFFF); // Exception handler list: empty
    memory.write32(block + 0x1C, block);      // Pointer to itself
}

int run(const Options& options) {
    const std::filesystem::path xbePath = options.gameData / "default.xbe";
    const xbe::XbeFile xbe(readFile(xbePath));
    core::logInfo("main", "Loaded " + xbePath.string() + ": " + xbe.certificate().titleName +
                              " (title " + xbe.titleIdText() + ")");

    core::GuestMemory memory;
    const kernel::LoadedImage image = kernel::loadXbe(xbe, memory);
    kernel::installKernel(memory, xbe);
    setUpProcessorControlBlock(memory);

    const std::uint32_t stackBottom = kernel::kMainStackTop - kernel::kMainStackSize;
    memory.commit(stackBottom, kernel::kMainStackSize);

    retricky_set_guest_layout(memory.hostBase(), image.codeStart, image.codeEnd);
    core::logInfo("main", "Starting the game at " + core::hex32(image.entryPoint));
    if (!retricky_run_guest_function(image.entryPoint, kernel::kMainStackTop,
                                     kernel::kProcessorControlBlockAddress)) {
        core::logError("main", "There is no translated code for the entry point. Run "
                               "tools/lifter/lift.py again and rebuild.");
        return 1;
    }
    core::logInfo("main", "The game's main function returned");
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
