#include "disk_importer.h"

#include "retricky/iso/disc_image.h"
#include "retricky/iso/extract.h"
#include "retricky/iso/known_discs.h"

#include <exception>
#include <system_error>
#include <utility>

namespace retricky::launcher {

namespace {

// The game's files take 3.0 GB. Building the game's code from them needs some
// more for a while.
constexpr std::uintmax_t kSpaceNeeded = 3'600'000'000;

} // namespace

DiskImporter::DiskImporter(std::filesystem::path folder) : folder_(std::move(folder)) {}

DiskImporter::~DiskImporter() {
    // An import keeps going until it is finished; the launcher waits for it.
    if (worker_.joinable()) {
        worker_.join();
    }
}

bool DiskImporter::diskImported() const {
    return std::filesystem::exists(folder_ / "game-data" / "default.xbe");
}

void DiskImporter::start(const std::filesystem::path& image) {
    if (state_ == State::kWorking) {
        return;
    }
    if (worker_.joinable()) {
        worker_.join();
    }
    bytesDone_ = 0;
    bytesTotal_ = 0;
    setMessage("Checking the disk...");
    state_ = State::kWorking;
    worker_ = std::thread(&DiskImporter::run, this, image);
}

int DiskImporter::percent() const {
    const std::uint64_t total = bytesTotal_;
    return total == 0 ? 0 : static_cast<int>(bytesDone_ * 100 / total);
}

std::string DiskImporter::message() const {
    const std::lock_guard<std::mutex> lock(messageLock_);
    return message_;
}

void DiskImporter::setMessage(const std::string& text) {
    const std::lock_guard<std::mutex> lock(messageLock_);
    message_ = text;
}

void DiskImporter::run(std::filesystem::path image) {
    const std::filesystem::path importing = folder_ / "game-data.importing";
    const std::filesystem::path gameData = folder_ / "game-data";
    try {
        iso::DiscImage disc(image);
        const iso::DiscIdentity identity = iso::identifyDisc(disc);
        if (!identity.supported) {
            setMessage(iso::unsupportedDiscMessage(identity));
            state_ = State::kFailed;
            return;
        }

        std::error_code error;
        std::filesystem::remove_all(importing, error); // Left from a stopped import.
        const std::filesystem::space_info space = std::filesystem::space(folder_, error);
        if (!error && space.available < kSpaceNeeded) {
            setMessage("There is not enough room on the drive ReTricky is on: the game needs "
                       "3.6 GB, and " +
                       std::to_string(space.available / 1'000'000) + " MB is free.");
            state_ = State::kFailed;
            return;
        }
        setMessage(std::string("Copying ") + identity.disc->name + " from your disc image...");
        iso::extractAll(disc, importing, [this](const iso::ExtractProgress& progress) {
            bytesDone_ = progress.bytesDone;
            bytesTotal_ = progress.bytesTotal;
        });

        // A game-data folder without the game (from an earlier, broken copy)
        // is moved aside rather than deleted.
        if (std::filesystem::exists(gameData)) {
            std::filesystem::rename(gameData, folder_ / "game-data.old");
        }
        std::filesystem::rename(importing, gameData);
        setMessage(std::string(identity.disc->name) + " is imported.");
        state_ = State::kDone;
    } catch (const std::exception& problem) {
        setMessage(std::string("The disk could not be imported: ") + problem.what());
        state_ = State::kFailed;
    }
}

} // namespace retricky::launcher
