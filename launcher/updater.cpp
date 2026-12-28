#include "updater.h"

#include "update_files.h"

#include "retricky/core/build_info.h"
#include "retricky/core/sha256.h"

#include <SDL3/SDL.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>
#include <system_error>
#include <utility>

namespace retricky::launcher {

namespace {

// Where GitHub describes ReTricky's latest release (launcher/CMakeLists.txt).
constexpr const char* kLatestReleaseAddress = RETRICKY_LATEST_RELEASE_ADDRESS;

#ifdef _WIN32
constexpr const char* kSystemName = "windows";
#elif defined(__APPLE__)
constexpr const char* kSystemName = "macos";
#else
constexpr const char* kSystemName = "linux";
#endif

// How long to wait before looking again whether a program is done.
constexpr std::chrono::milliseconds kLookAgain{50};

// A program that comes with the system. On Windows that is the one in the
// system's own folder: another tar on the PC (such as Git's) may not open zips.
std::string systemProgram(const std::string& name) {
#ifdef _WIN32
    char folder[MAX_PATH] = {};
    const UINT length = GetSystemDirectoryA(folder, MAX_PATH);
    return std::string(folder, length) + "\\" + name + ".exe";
#else
    return name;
#endif
}

// Where an update is downloaded and unpacked. On the same drive as ReTricky, so that
// the files only have to be moved.
std::filesystem::path updatesFolder(const std::filesystem::path& folder) {
    return folder / "user-data" / "updates";
}

// What GitHub said the last time. Its notes show at once when the launcher opens, and
// also without a network.
std::filesystem::path lastAnswerPath(const std::filesystem::path& folder) {
    return folder / "user-data" / "latest-release.json";
}

std::string readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

// Starts a program without a console window. Null if it could not be started.
SDL_Process* startProgram(const std::vector<std::string>& arguments, SDL_ProcessIO output) {
    std::vector<const char*> pointers;
    for (const std::string& argument : arguments) {
        pointers.push_back(argument.c_str());
    }
    pointers.push_back(nullptr);

    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, pointers.data());
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, output);
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    SDL_Process* process = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    return process;
}

std::string sha256OfFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    core::Sha256 hasher;
    std::vector<char> buffer(1 << 20);
    while (file) {
        file.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        hasher.update(buffer.data(), static_cast<std::size_t>(file.gcount()));
    }
    return core::Sha256::toHex(hasher.finish());
}

// The folder in an unpacked zip that holds the files: the zip itself, or the
// single folder in it.
std::filesystem::path contentsOf(const std::filesystem::path& unpacked) {
    std::error_code error;
    std::vector<std::filesystem::path> entries;
    for (const auto& entry : std::filesystem::directory_iterator(unpacked, error)) {
        entries.push_back(entry.path());
    }
    const bool singleFolder = entries.size() == 1 && std::filesystem::is_directory(entries[0]);
    return singleFolder ? entries[0] : unpacked;
}

} // namespace

Updater::Updater(std::filesystem::path folder) : folder_(std::move(folder)) {}

Updater::~Updater() {
    stopping_ = true;
    if (worker_.joinable()) {
        worker_.join();
    }
}

void Updater::startChecking() {
    justUpdated_ = wasJustUpdated(folder_);
    setLatestRelease(readRelease(readFile(lastAnswerPath(folder_)), kSystemName));
    state_ = State::kChecking;
    worker_ = std::thread(&Updater::check, this);
}

void Updater::startInstalling() {
    if (state_ != State::kAvailable && state_ != State::kFailed) {
        return;
    }
    if (worker_.joinable()) {
        worker_.join();
    }
    percent_ = 0;
    state_ = State::kInstalling;
    worker_ = std::thread(&Updater::install, this);
}

void Updater::openLauncherAgain() {
    SDL_Process* process =
        startProgram({(folder_ / kLauncherProgram).string()}, SDL_PROCESS_STDIO_NULL);
    if (process) {
        SDL_DestroyProcess(process); // It keeps running.
    }
}

std::string Updater::newVersion() const {
    const std::lock_guard<std::mutex> guard(lock_);
    return versionText(newRelease_.version);
}

std::optional<Release> Updater::latestRelease() const {
    const std::lock_guard<std::mutex> guard(lock_);
    return latestRelease_;
}

void Updater::setLatestRelease(const std::optional<Release>& release) {
    if (release && !isNewer(core::version(), release->version)) {
        const std::lock_guard<std::mutex> guard(lock_);
        latestRelease_ = release;
    }
}

std::string Updater::message() const {
    const std::lock_guard<std::mutex> guard(lock_);
    return message_;
}

std::optional<std::string> Updater::runProgram(const std::vector<std::string>& arguments) {
    SDL_Process* process = startProgram(arguments, SDL_PROCESS_STDIO_APP);
    if (!process) {
        return std::nullopt;
    }

    // Read while it runs: a program waits when nobody takes what it prints.
    SDL_IOStream* output = SDL_GetProcessOutput(process);
    std::string text;
    while (!stopping_) {
        char part[4096];
        const std::size_t size = SDL_ReadIO(output, part, sizeof(part));
        text.append(part, size);

        if (size == 0) {
            if (SDL_GetIOStatus(output) != SDL_IO_STATUS_NOT_READY) {
                break; // The end.
            }

            std::this_thread::sleep_for(kLookAgain);
        }
    }

    if (stopping_) {
        SDL_KillProcess(process, true);
    }

    SDL_WaitProcess(process, true, nullptr);
    SDL_DestroyProcess(process);
    return stopping_ ? std::nullopt : std::optional(text);
}

void Updater::fail(const std::string& why) {
    {
        const std::lock_guard<std::mutex> guard(lock_);
        message_ = why;
    }
    state_ = State::kFailed;
}

void Updater::check() {
    // The launcher from before the update may still be closing: give it a while.
    for (int tries = 0; !removeReplacedFiles(folder_) && tries < 100 && !stopping_; ++tries) {
        std::this_thread::sleep_for(kLookAgain);
    }

    // A download that was stopped is of no more use.
    std::error_code ignored;
    std::filesystem::remove_all(updatesFolder(folder_), ignored);

    // No answer means offline, or no release published yet.
    const std::optional<std::string> answer =
        runProgram({systemProgram("curl"), "--silent", "--fail", "--location", "--max-time", "20",
                    "--header", "Accept: application/vnd.github+json", "--user-agent",
                    "ReTricky-launcher", kLatestReleaseAddress});

    const std::optional<Release> latest = answer ? readRelease(*answer, kSystemName) : std::nullopt;
    if (latest) {
        setLatestRelease(latest);
        std::filesystem::create_directories(folder_ / "user-data", ignored);
        std::ofstream(lastAnswerPath(folder_), std::ios::binary) << *answer;
    }

    if (!latest) {
        state_ = State::kUnknown;
    } else if (!isNewer(latest->version, core::version())) {
        state_ = State::kUpToDate;
    } else if (!latest->download) {
        state_ = State::kUnknown; // Newer, but with no download for this system.
    } else {
        {
            const std::lock_guard<std::mutex> guard(lock_);
            newRelease_ = *latest;
        }

        state_ = State::kAvailable;
    }
}

bool Updater::download(const ReleaseDownload& update, const std::filesystem::path& target) {
    // Gives up when almost nothing has come for a minute, not after a fixed
    // time: a slow connection may need long.
    SDL_Process* process = startProgram({systemProgram("curl"), "--silent", "--fail", "--location",
                                         "--connect-timeout", "20", "--speed-limit", "1000",
                                         "--speed-time", "60", "--user-agent", "ReTricky-launcher",
                                         "--output", target.string(), update.address},
                                        SDL_PROCESS_STDIO_NULL);
    if (!process) {
        return false;
    }

    std::error_code notYet;
    while (!SDL_WaitProcess(process, false, nullptr)) {
        if (stopping_) {
            SDL_KillProcess(process, true);
            SDL_WaitProcess(process, true, nullptr);
            break;
        }

        const std::uintmax_t size = std::filesystem::file_size(target, notYet);
        if (!notYet && update.size > 0) {
            percent_ = static_cast<int>(std::min<std::uintmax_t>(size * 100 / update.size, 100));
        }

        std::this_thread::sleep_for(kLookAgain);
    }

    SDL_DestroyProcess(process);
    return !stopping_ && std::filesystem::file_size(target, notYet) == update.size && !notYet;
}

void Updater::install() {
    ReleaseDownload update;
    {
        const std::lock_guard<std::mutex> guard(lock_);
        update = *newRelease_.download;
    }
    const std::filesystem::path work = updatesFolder(folder_);
    const std::filesystem::path zip = work / "update.zip";
    const std::filesystem::path unpacked = work / "unpacked";
    std::error_code error;
    std::filesystem::remove_all(work, error);
    std::filesystem::create_directories(unpacked, error);

    if (!download(update, zip)) {
        fail("The update could not be downloaded.");
        return;
    }

    if (sha256OfFile(zip) != update.sha256) {
        std::filesystem::remove_all(work, error);
        fail("The downloaded update is damaged.");
        return;
    }
#if defined(_WIN32) || defined(__APPLE__)
    runProgram({systemProgram("tar"), "-xf", zip.string(), "-C", unpacked.string()});
#else
    runProgram({systemProgram("unzip"), "-q", "-o", zip.string(), "-d", unpacked.string()});
#endif
    if (stopping_) {
        return;
    }

    const std::string problem = putUpdateInPlace(contentsOf(unpacked), folder_);
    std::filesystem::remove_all(work, error);
    if (!problem.empty()) {
        // The details are long and full of paths: they go in a log.
        std::filesystem::create_directories(folder_ / "logs", error);
        std::ofstream(folder_ / "logs" / "update.log") << problem << "\n";
        fail("Some files could not be replaced. Close other programs and try again.");
        return;
    }

    state_ = State::kInstalled;
}

} // namespace retricky::launcher
