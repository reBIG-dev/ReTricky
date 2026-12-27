// rtinstall: prepares the user's own game disc for ReTricky.
//
// Usage:
//   rtinstall identify <disc image>               Check that the disc is supported
//   rtinstall list     <disc image>               List the files on the disc
//   rtinstall xbe      <disc image>               Show the layout of the game executable
//   rtinstall extract  <disc image> <folder>      Copy the game files into a folder
//   rtinstall verify   <folder>                   Check extracted files against their manifest
//
// Exit codes: 0 success, 1 failure (the reason is printed), 2 wrong usage.
// The launcher will call the same library code; this tool exists for testing and
// for people who prefer the command line.

#include "retricky/core/build_info.h"
#include "retricky/iso/disc_image.h"
#include "retricky/iso/extract.h"
#include "retricky/iso/known_discs.h"
#include "retricky/xbe/xbe_file.h"

#include <cstdio>
#include <exception>
#include <string>
#include <vector>

namespace {

using namespace retricky;

void printUsage() {
    std::printf("%s\n\n", core::summary().c_str());
    std::printf("Usage:\n"
                "  rtinstall identify <disc image>\n"
                "  rtinstall list     <disc image>\n"
                "  rtinstall xbe      <disc image>\n"
                "  rtinstall extract  <disc image> <folder>\n"
                "  rtinstall verify   <folder>\n");
}

int identify(const std::string& imagePath) {
    iso::DiscImage image(imagePath);
    const iso::DiscIdentity identity = iso::identifyDisc(image);
    if (!identity.supported) {
        std::fprintf(stderr, "%s\n", iso::unsupportedDiscMessage(identity).c_str());
        return 1;
    }
    std::printf("Supported disc: %s\n", identity.disc->name);
    std::printf("default.xbe SHA-256: %s\n", identity.xbeSha256.c_str());
    std::printf("Game partition starts at byte %llu\n",
                static_cast<unsigned long long>(image.partitionOffset()));
    return 0;
}

int list(const std::string& imagePath) {
    iso::DiscImage image(imagePath);
    std::uint64_t totalBytes = 0;
    int fileCount = 0;
    for (const iso::DiscFile& file : image.files()) {
        if (file.isDirectory) {
            std::printf("%12s  %s/\n", "", file.path.c_str());
        } else {
            std::printf("%12u  %s\n", file.size, file.path.c_str());
            totalBytes += file.size;
            ++fileCount;
        }
    }
    std::printf("%d files, %llu bytes\n", fileCount, static_cast<unsigned long long>(totalBytes));
    return 0;
}

int showXbe(const std::string& imagePath) {
    iso::DiscImage image(imagePath);
    const iso::DiscFile* executable = image.find("default.xbe");
    if (executable == nullptr) {
        std::fprintf(stderr, "The disc image has no default.xbe\n");
        return 1;
    }
    const xbe::XbeFile xbe(image.readWholeFile(*executable));
    const xbe::Certificate& certificate = xbe.certificate();

    std::printf("Title:          %s\n", certificate.titleName.c_str());
    std::printf("Title ID:       %s\n", xbe.titleIdText().c_str());
    std::printf("Version:        %u\n", certificate.version);
    std::printf("Region flags:   0x%X\n", certificate.gameRegion);
    std::printf("Build:          %s\n",
                xbe.buildKind() == xbe::BuildKind::Retail ? "retail" : "debug");
    std::printf("Base address:   0x%08X\n", xbe.baseAddress());
    std::printf("Entry point:    0x%08X\n", xbe.entryPoint());
    std::printf("Kernel imports: %zu\n", xbe.kernelImports().size());

    std::printf("\nSections:\n");
    for (const xbe::Section& section : xbe.sections()) {
        std::printf("  %-10s  address 0x%08X  size %8u  %s%s\n", section.name.c_str(),
                    section.virtualAddress, section.virtualSize, section.writable ? "W" : "-",
                    section.executable ? "X" : "-");
    }

    std::printf("\nLibraries:\n");
    for (const xbe::LibraryVersion& library : xbe.libraries()) {
        std::printf("  %-8s  %u.%u.%u\n", library.name.c_str(), library.major, library.minor,
                    library.build);
    }
    return 0;
}

int extract(const std::string& imagePath, const std::string& folder) {
    iso::DiscImage image(imagePath);
    const iso::DiscIdentity identity = iso::identifyDisc(image);
    if (!identity.supported) {
        std::fprintf(stderr, "%s\n", iso::unsupportedDiscMessage(identity).c_str());
        return 1;
    }

    int lastPercent = -1;
    iso::extractAll(image, folder, [&lastPercent](const iso::ExtractProgress& progress) {
        const int percent =
            progress.bytesTotal == 0 ? 100 : int(progress.bytesDone * 100 / progress.bytesTotal);
        if (percent != lastPercent) {
            std::printf("\rExtracting... %3d%%", percent);
            std::fflush(stdout);
            lastPercent = percent;
        }
    });
    std::printf("\nExtracted %s to %s\n", identity.disc->name, folder.c_str());
    return 0;
}

int verify(const std::string& folder) {
    const std::vector<iso::VerifyProblem> problems = iso::verifyExtracted(folder);
    if (problems.empty()) {
        std::printf("All extracted files match the manifest.\n");
        return 0;
    }
    for (const iso::VerifyProblem& problem : problems) {
        std::fprintf(stderr, "%s: %s\n", problem.path.c_str(), problem.reason.c_str());
    }
    std::fprintf(stderr, "%zu file(s) differ from the manifest.\n", problems.size());
    return 1;
}

} // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> args(argv + 1, argv + argc);
    try {
        if (args.size() == 2 && args[0] == "identify") {
            return identify(args[1]);
        }

        if (args.size() == 2 && args[0] == "list") {
            return list(args[1]);
        }

        if (args.size() == 2 && args[0] == "xbe") {
            return showXbe(args[1]);
        }

        if (args.size() == 3 && args[0] == "extract") {
            return extract(args[1], args[2]);
        }

        if (args.size() == 2 && args[0] == "verify") {
            return verify(args[1]);
        }
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Error: %s\n", error.what());
        return 1;
    }

    printUsage();
    return 2;
}
