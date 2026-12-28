#include "install_only.h"

#include "disk_importer.h"
#include "game_builder.h"

#include "retricky/iso/disc_image.h"
#include "retricky/iso/known_discs.h"

#include <chrono>
#include <exception>
#include <string>
#include <thread>

namespace retricky::launcher {

namespace {

constexpr std::chrono::milliseconds kLookAgain{200};

// How much of the whole is done once the files are copied. Building takes longer.
constexpr int kCopiedPercent = 30;

// Why a disc image cannot be used, or "" if it can.
std::string problemWith(const std::filesystem::path& image) {
    try {
        iso::DiscImage disc(image);
        const iso::DiscIdentity identity = iso::identifyDisc(disc);
        return identity.supported ? "" : iso::unsupportedDiscMessage(identity);
    } catch (const std::exception& problem) {
        return problem.what();
    }
}

void writeProgress(std::ostream& output, int percent, const std::string& message) {
    output << "progress " << percent / 100 << '.' << percent / 10 % 10 << percent % 10 << ' '
           << message << std::endl; // At once: the other program shows it.
}

// Waits until a DiskImporter or a GameBuilder is done, and writes how far it is, from
// `first` to `last` percent of the whole. Returns whether it worked.
template <typename Work> bool follow(const Work& work, int first, int last, std::ostream& output) {
    std::string lastMessage;
    int lastPercent = -1;
    while (work.state() == Work::State::kWorking) {
        const std::string message = work.message();
        const int percent = first + (last - first) * work.percent() / 100;
        if (message != lastMessage || percent != lastPercent) {
            writeProgress(output, percent, message);
            lastMessage = message;
            lastPercent = percent;
        }
        std::this_thread::sleep_for(kLookAgain);
    }

    if (work.state() == Work::State::kFailed) {
        output << work.message() << std::endl;
    }
    return work.state() == Work::State::kDone;
}

} // namespace

int installOnly(const std::filesystem::path& folder, const std::filesystem::path& programFolder,
                const std::filesystem::path& image, std::ostream& output) {
    DiskImporter importer(folder);
    GameBuilder builder(folder, programFolder);
    if (importer.diskImported() && !builder.needed()) {
        output << "progress 1 Already built" << std::endl;
        return 0;
    }

    int done = 1;
    if (!importer.diskImported()) {
        if (image.empty()) {
            output << "Choose the image (.iso) of your own SSX Tricky disc (Xbox, USA)."
                   << std::endl;
            return 1;
        }

        writeProgress(output, done, "Checking your copy");
        if (const std::string problem = problemWith(image); !problem.empty()) {
            output << "wrong-input game " << problem << std::endl;
            return 1;
        }

        importer.start(image);
        if (!follow(importer, done, kCopiedPercent, output)) {
            return 1;
        }
        done = kCopiedPercent;
    }

    if (builder.needed()) {
        builder.start();
        if (!follow(builder, done, 99, output)) {
            return 1;
        }
    }

    writeProgress(output, 100, "Installed");
    return 0;
}

} // namespace retricky::launcher
