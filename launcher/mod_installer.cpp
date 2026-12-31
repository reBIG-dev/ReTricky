#include "mod_installer.h"

#include "system_programs.h"

#include "retricky/modding/mod_texts.h"

#include <algorithm>
#include <cstdint>
#include <system_error>
#include <utility>

namespace retricky::launcher {

namespace {

using State = ModInstaller::Progress::State;

// If the folder holds just one folder and nothing else, that one, as most archives have. The
// folders "title" and "camera" stay, as their names say what is in them.
std::filesystem::path withoutWrapper(const std::filesystem::path& folder) {
    std::error_code problem;
    std::vector<std::filesystem::path> entries;
    for (const auto& entry : std::filesystem::directory_iterator(folder, problem)) {
        entries.push_back(entry.path());
    }
    const bool wrapper = entries.size() == 1 && std::filesystem::is_directory(entries[0], problem);
    const std::string name =
        wrapper ? mod_texts::inSmallLetters(mod_texts::utf8(entries[0].filename())) : "";
    return wrapper && name != "title" && name != "camera" ? entries[0] : folder;
}

// The folder in an unpacked archive that holds the mod. Many archives on TrickyHub have one
// folder for OpenTricky and one for ReTricky: then only ReTricky's counts.
std::filesystem::path modIn(const std::filesystem::path& unpacked) {
    const std::filesystem::path folder = withoutWrapper(unpacked);
    std::error_code problem;
    const bool forEachGame = std::filesystem::is_directory(folder / "ReTricky", problem);
    return withoutWrapper(forEachGame ? folder / "ReTricky" : folder);
}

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
                      const std::filesystem::path& target, const std::atomic<bool>& stopping) {
    // Both programs keep what they unpack inside the folder, whatever the archive says.
#if defined(_WIN32) || defined(__APPLE__)
    const bool done = runToEnd(
        {systemProgram("tar"), "-xf", archive.string(), "-C", unpacked.string()}, stopping);
#else
    const bool done = runToEnd(
        {systemProgram("unzip"), "-q", "-o", archive.string(), "-d", unpacked.string()}, stopping);
#endif
    std::error_code problem;
    if (!done || std::filesystem::is_empty(unpacked, problem) || hasLinks(unpacked)) {
        return "it could not be unpacked. Details, View on TrickyHub has the file itself.";
    }

    std::filesystem::create_directories(target.parent_path(), problem);
    std::filesystem::rename(modIn(unpacked), target, problem);
    return problem ? "it could not be put in the mods folder." : "";
}

ModInstaller::ModInstaller(std::filesystem::path modsFolder, std::filesystem::path workFolder)
    : modsFolder_(std::move(modsFolder)), workFolder_(std::move(workFolder)) {}

ModInstaller::~ModInstaller() {
    stopping_ = true;
    if (worker_.joinable()) {
        worker_.join();
    }
}

std::filesystem::path ModInstaller::folderOf(const CommunityMod& mod) const {
    return modsFolder_ / mod.folder() / mod.id;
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
        message_ = problem.empty() ? Message{mod.title + " is in mods/" + mod.folder() + ".", true}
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
    return unpackMod(archive, unpacked, folderOf(mod), stopping_);
}

} // namespace retricky::launcher
