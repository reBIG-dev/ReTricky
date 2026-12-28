#include "mod_installer.h"

#include "mod_places.h"
#include "system_programs.h"

#include <algorithm>
#include <cstdint>
#include <system_error>
#include <utility>

namespace retricky::launcher {

namespace {

using State = ModInstaller::Progress::State;

// A link in an archive could lead anywhere on the PC. No mod needs one.
bool hasLinks(const std::filesystem::path& folder) {
    std::error_code problem;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder, problem)) {
        if (entry.is_symlink(problem)) {
            return true;
        }
    }
    return static_cast<bool>(problem);
}

} // namespace

std::string unpackMod(const std::filesystem::path& archive, const std::filesystem::path& unpacked,
                      const std::filesystem::path& mods, const std::string& kind,
                      const std::string& id, ModPlaces& places, const std::atomic<bool>& stopping) {
    // Both programs keep what they unpack inside the folder, whatever the archive says.
#ifdef _WIN32
    const bool done = runToEnd(
        {systemProgram("tar"), "-xf", archive.string(), "-C", unpacked.string()}, stopping);
#elif defined(__APPLE__)
    // Without the option, a Mac's tar gives up on some zips with a folder "__MACOSX".
    const bool done = runToEnd({systemProgram("tar"), "--options", "zip:!mac-ext", "-xf",
                                archive.string(), "-C", unpacked.string()},
                               stopping);
#else
    const bool done = runToEnd(
        {systemProgram("unzip"), "-q", "-o", archive.string(), "-d", unpacked.string()}, stopping);
#endif
    std::error_code problem;
    if (!done || std::filesystem::is_empty(unpacked, problem) || hasLinks(unpacked)) {
        return "it could not be unpacked. Details, View on TrickyHub has the file itself.";
    }

    std::vector<std::string> itsPlaces;
    bool isComplete = true;
    for (const ModPart& part : partsOfMod(unpacked, kind, id)) {
        if (std::optional<std::string> place = putInMods(part, mods, id)) {
            itsPlaces.push_back(std::move(*place));
        } else {
            isComplete = false;
        }
    }
    const bool isKept = itsPlaces.empty() || places.set(id, itsPlaces);
    return isComplete && isKept ? "" : "it could not be put in the mods folder.";
}

ModInstaller::ModInstaller(std::filesystem::path modsFolder, std::filesystem::path workFolder,
                           const std::filesystem::path& placesFile)
    : modsFolder_(std::move(modsFolder)), workFolder_(std::move(workFolder)), places_(placesFile) {}

ModInstaller::~ModInstaller() {
    stopping_ = true;
    if (worker_.joinable()) {
        worker_.join();
    }
}

std::filesystem::path ModInstaller::folderOf(const CommunityMod& mod) const {
    const std::lock_guard<std::mutex> guard(lock_);
    const std::string place = places_.find(mod.id, modsFolder_);
    return place.empty() ? modsFolder_ / mod.folder() / mod.id
                         : modsFolder_ / std::u8string(place.begin(), place.end());
}

ModInstaller::Progress ModInstaller::progressOf(const CommunityMod& mod) const {
    {
        const std::lock_guard<std::mutex> guard(lock_);
        const auto job = std::ranges::find_if(
            jobs_, [&mod](const Job& other) { return other.mod.id == mod.id; });
        if (job != jobs_.end() && job->progress.state != State::kInstalled) {
            return job->progress;
        }
    }

    // The player may have deleted it, or it is from an earlier time.
    std::error_code problem;
    const bool here = !mod.folder().empty() && std::filesystem::exists(folderOf(mod), problem);
    return {here ? State::kInstalled : State::kNotHere, 0};
}

void ModInstaller::install(const CommunityMod& mod) {
    const State state = progressOf(mod).state;
    if (mod.folder().empty() || (state != State::kNotHere && state != State::kFailed)) {
        return;
    }

    bool start = false;
    {
        const std::lock_guard<std::mutex> guard(lock_);
        std::erase_if(jobs_, [&mod](const Job& other) { return other.mod.id == mod.id; });
        jobs_.push_back({mod, {State::kWaiting, 0}});
        start = !std::exchange(working_, true);
    }
    changed_ = true;

    if (start) {
        if (worker_.joinable()) {
            worker_.join(); // It has nothing left to do.
        }
        worker_ = std::thread(&ModInstaller::work, this);
    }
}

std::optional<ModInstaller::Message> ModInstaller::takeMessage() {
    const std::lock_guard<std::mutex> guard(lock_);
    return std::exchange(message_, std::nullopt);
}

void ModInstaller::show(const std::string& id, Progress progress) {
    const std::lock_guard<std::mutex> guard(lock_);
    for (Job& job : jobs_) {
        if (job.mod.id == id) {
            job.progress = progress;
        }
    }
    changed_ = true;
}

void ModInstaller::work() {
    while (true) {
        CommunityMod mod;
        {
            const std::lock_guard<std::mutex> guard(lock_);
            const auto next = std::ranges::find_if(
                jobs_, [](const Job& job) { return job.progress.state == State::kWaiting; });
            if (stopping_ || next == jobs_.end()) {
                working_ = false;
                return;
            }
            mod = next->mod;
        }

        const std::string problem = installNow(mod);
        std::error_code ignored;
        std::filesystem::remove_all(workFolder_, ignored);

        show(mod.id, {problem.empty() ? State::kInstalled : State::kFailed, 0});
        const std::lock_guard<std::mutex> guard(lock_);
        const std::string place = places_.find(mod.id, modsFolder_);
        message_ = problem.empty() ? Message{mod.title + " is in mods/" + place + ".", true}
                                   : Message{mod.title + ": " + problem, false};
    }
}

std::string ModInstaller::installNow(const CommunityMod& mod) {
    const std::filesystem::path archive = workFolder_ / "download.zip";
    const std::filesystem::path unpacked = workFolder_ / "unpacked";
    std::error_code problem;
    std::filesystem::remove_all(workFolder_, problem);
    std::filesystem::create_directories(unpacked, problem);
    if (problem) {
        return "the folder for downloads could not be made.";
    }

    // Gives up when almost nothing has come for a minute, not after a fixed time: a slow
    // connection may need long.
    show(mod.id, {State::kDownloading, 0});
    int shownPercent = 0;
    std::error_code notYet;
    const bool downloaded = runToEnd(
        {systemProgram("curl"), "--silent", "--fail", "--location", "--proto", "=https",
         "--connect-timeout", "20", "--speed-limit", "1000", "--speed-time", "60", "--user-agent",
         "ReTricky-launcher", "--output", archive.string(), mod.downloadAddress()},
        stopping_, [&] {
            const std::uintmax_t size = std::filesystem::file_size(archive, notYet);
            if (notYet || mod.size == 0) {
                return;
            }
            const auto percent =
                static_cast<int>(std::min<std::uintmax_t>(size * 100 / mod.size, 100));
            if (percent != shownPercent) {
                shownPercent = percent;
                show(mod.id, {State::kDownloading, percent});
            }
        });
    if (!downloaded || std::filesystem::file_size(archive, notYet) != mod.size) {
        return "it could not be downloaded.";
    }

    show(mod.id, {State::kUnpacking, 100});
    ModPlaces places = [this] {
        const std::lock_guard<std::mutex> guard(lock_);
        return places_;
    }();
    const std::string failure =
        unpackMod(archive, unpacked, modsFolder_, mod.folder(), mod.id, places, stopping_);
    const std::lock_guard<std::mutex> guard(lock_);
    places_ = std::move(places);
    return failure;
}

} // namespace retricky::launcher
