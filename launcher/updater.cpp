#include "updater.h"

#include "retricky/core/build_info.h"
#include "retricky/core/sha256.h"

#include <SDL3/SDL.h>

#include <cctype>
#include <cstdio>
#include <fstream>
#include <optional>
#include <system_error>
#include <utility>
#include <vector>

namespace retricky::launcher {

namespace {

// Where ReTricky's releases are published.
constexpr const char* kLatestReleaseAddress =
    "https://api.github.com/repos/reBIG-dev/ReTricky/releases/latest";

#ifdef _WIN32
constexpr const char* kSystemName = "windows";
#elif defined(__APPLE__)
constexpr const char* kSystemName = "macos";
#else
constexpr const char* kSystemName = "linux";
#endif

// Runs a program and waits for it, without a console window, and gives what
// it printed. Nothing if it could not be started. (Programs started this way
// give no exit code, so callers check what came out instead.)
std::optional<std::string> runProgram(const std::vector<std::string>& arguments) {
    std::vector<const char*> pointers;
    for (const std::string& argument : arguments) {
        pointers.push_back(argument.c_str());
    }
    pointers.push_back(nullptr);

    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, pointers.data());
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    SDL_Process* process = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    if (!process) {
        return std::nullopt;
    }
    std::size_t size = 0;
    void* output = SDL_ReadProcess(process, &size, nullptr);
    SDL_DestroyProcess(process);
    std::string text;
    if (output) {
        text.assign(static_cast<const char*>(output), size);
        SDL_free(output);
    }
    return text;
}

// Finds the next "key": value in GitHub's answer, from `position` on, and
// moves `position` past it. Gives the value's text if it is a string, and an
// empty text if it is something else (such as null). This is enough for the
// few fields read here; it is not a general JSON reader.
std::optional<std::string> nextValue(const std::string& json, const std::string& key,
                                     std::size_t& position) {
    const std::string quotedKey = "\"" + key + "\"";
    std::size_t at = json.find(quotedKey, position);
    while (at != std::string::npos) {
        std::size_t next = at + quotedKey.size();
        while (next < json.size() && std::isspace(static_cast<unsigned char>(json[next]))) {
            ++next;
        }
        if (next < json.size() && json[next] == ':') {
            ++next;
            while (next < json.size() && std::isspace(static_cast<unsigned char>(json[next]))) {
                ++next;
            }
            std::string value;
            if (next < json.size() && json[next] == '"') {
                for (++next; next < json.size() && json[next] != '"'; ++next) {
                    if (json[next] == '\\' && next + 1 < json.size()) {
                        ++next; // Keep the escaped character (\" or \/) as it is.
                    }
                    value += json[next];
                }
            }
            position = next;
            return value;
        }
        at = json.find(quotedKey, at + 1); // The text was a value, not a key.
    }
    return std::nullopt;
}

// Reads "v1.2.3" or "1.2.3".
std::optional<core::Version> parseVersion(std::string text) {
    if (!text.empty() && (text[0] == 'v' || text[0] == 'V')) {
        text.erase(0, 1);
    }
    core::Version version;
    if (std::sscanf(text.c_str(), "%d.%d.%d", &version.major, &version.minor, &version.patch) !=
        3) {
        return std::nullopt;
    }
    return version;
}

bool isNewer(const core::Version& a, const core::Version& b) {
    if (a.major != b.major) {
        return a.major > b.major;
    }
    if (a.minor != b.minor) {
        return a.minor > b.minor;
    }
    return a.patch > b.patch;
}

std::string lowerCase(std::string text) {
    for (char& letter : text) {
        letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    }
    return text;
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

// True for paths inside game-data or user-data, which updates never touch.
bool belongsToThePlayer(const std::filesystem::path& relative) {
    if (relative.empty()) {
        return false;
    }
    const std::string first = lowerCase(relative.begin()->string());
    return first == "game-data" || first == "user-data";
}

// Deletes the *.old files a previous update left behind.
void removeOldFiles(const std::filesystem::path& folder) {
    std::error_code error;
    std::filesystem::recursive_directory_iterator entry(folder, error);
    for (; !error && entry != std::filesystem::recursive_directory_iterator();
         entry.increment(error)) {
        const std::filesystem::path relative = entry->path().lexically_relative(folder);
        if (belongsToThePlayer(relative)) {
            entry.disable_recursion_pending();
            continue;
        }
        if (entry->is_regular_file() && entry->path().extension() == ".old") {
            std::error_code ignored;
            std::filesystem::remove(entry->path(), ignored);
        }
    }
}

} // namespace

Updater::Updater(std::filesystem::path folder) : folder_(std::move(folder)) {}

Updater::~Updater() {
    if (worker_.joinable()) {
        worker_.join();
    }
}

void Updater::startChecking() {
    removeOldFiles(folder_);
    state_ = State::kChecking;
    worker_ = std::thread(&Updater::check, this);
}

void Updater::startInstalling() {
    if (state_ != State::kAvailable) {
        return;
    }
    if (worker_.joinable()) {
        worker_.join();
    }
    state_ = State::kInstalling;
    worker_ = std::thread(&Updater::install, this);
}

void Updater::openLauncherAgain() {
#ifdef _WIN32
    const std::string program = (folder_ / "retricky-launcher.exe").string();
#else
    const std::string program = (folder_ / "retricky-launcher").string();
#endif
    const char* arguments[] = {program.c_str(), nullptr};
    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, arguments);
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    SDL_Process* process = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    if (process) {
        SDL_DestroyProcess(process);
    }
}

std::string Updater::newVersion() const {
    const std::lock_guard<std::mutex> guard(lock_);
    return newVersion_;
}

std::string Updater::message() const {
    const std::lock_guard<std::mutex> guard(lock_);
    return message_;
}

void Updater::fail(const std::string& why) {
    {
        const std::lock_guard<std::mutex> guard(lock_);
        message_ = why;
    }
    state_ = State::kFailed;
}

void Updater::check() {
    // No answer means offline, or no release published yet.
    const std::optional<std::string> answer =
        runProgram({"curl", "--silent", "--fail", "--location", "--max-time", "20", "--header",
                    "Accept: application/vnd.github+json", "--header",
                    "User-Agent: ReTricky-launcher", kLatestReleaseAddress});
    if (!answer || answer->empty()) {
        state_ = State::kUnknown;
        return;
    }

    std::size_t position = 0;
    const std::optional<std::string> tag = nextValue(*answer, "tag_name", position);
    const std::optional<core::Version> latest = tag ? parseVersion(*tag) : std::nullopt;
    if (!latest) {
        state_ = State::kUnknown;
        return;
    }
    if (!isNewer(*latest, core::version())) {
        state_ = State::kUpToDate;
        return;
    }

    // The release's files: each has a name, a digest ("sha256:...") and a
    // download address, in that order.
    position = answer->find("\"assets\"");
    while (position != std::string::npos) {
        const std::optional<std::string> name = nextValue(*answer, "name", position);
        const std::optional<std::string> digest = nextValue(*answer, "digest", position);
        const std::optional<std::string> url = nextValue(*answer, "browser_download_url", position);
        if (!name || !digest || !url) {
            break;
        }
        const std::string lowerName = lowerCase(*name);
        const bool forThisSystem = lowerName.find(kSystemName) != std::string::npos &&
                                   lowerName.size() > 4 &&
                                   lowerName.compare(lowerName.size() - 4, 4, ".zip") == 0;
        if (forThisSystem && digest->rfind("sha256:", 0) == 0) {
            const std::lock_guard<std::mutex> guard(lock_);
            newVersion_ = std::to_string(latest->major) + "." + std::to_string(latest->minor) +
                          "." + std::to_string(latest->patch);
            downloadName_ = *name;
            downloadUrl_ = *url;
            downloadSha256_ = lowerCase(digest->substr(7));
            state_ = State::kAvailable;
            return;
        }
    }
    state_ = State::kUnknown; // Newer, but with no download for this system.
}

void Updater::install() {
    std::string name;
    std::string url;
    std::string sha256;
    {
        const std::lock_guard<std::mutex> guard(lock_);
        name = downloadName_;
        url = downloadUrl_;
        sha256 = downloadSha256_;
    }
    const std::filesystem::path updates = folder_ / "user-data" / "updates";
    const std::filesystem::path zip = updates / name;
    const std::filesystem::path unpacked = updates / "unpacked";
    std::error_code error;
    std::filesystem::remove_all(unpacked, error);
    std::filesystem::remove(zip, error);
    std::filesystem::create_directories(unpacked, error);

    runProgram({"curl", "--silent", "--fail", "--location", "--header",
                "User-Agent: ReTricky-launcher", "--output", zip.string(), url});
    if (!std::filesystem::exists(zip)) {
        fail("The update could not be downloaded.");
        return;
    }
    if (sha256OfFile(zip) != sha256) {
        fail("The downloaded update is damaged (its SHA-256 does not match). Try again later.");
        return;
    }
#if defined(_WIN32) || defined(__APPLE__)
    runProgram({"tar", "-xf", zip.string(), "-C", unpacked.string()});
#else
    runProgram({"unzip", "-q", "-o", zip.string(), "-d", unpacked.string()});
#endif
    std::vector<std::filesystem::path> topLevel;
    for (const auto& entry : std::filesystem::directory_iterator(unpacked, error)) {
        topLevel.push_back(entry.path());
    }
    if (topLevel.empty()) {
        fail("The update could not be unpacked.");
        return;
    }

    // A zip holding a single folder: its contents are the update.
    std::filesystem::path root = unpacked;
    if (topLevel.size() == 1 && std::filesystem::is_directory(topLevel[0])) {
        root = topLevel[0];
    }

    try {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
            const std::filesystem::path relative = entry.path().lexically_relative(root);
            if (!entry.is_regular_file() || belongsToThePlayer(relative)) {
                continue;
            }
            const std::filesystem::path target = folder_ / relative;
            std::filesystem::create_directories(target.parent_path());
            if (std::filesystem::exists(target)) {
                std::filesystem::path old = target;
                old += ".old";
                std::filesystem::remove(old, error);
                std::filesystem::rename(target, old);
            }
            std::filesystem::copy_file(entry.path(), target);
        }
    } catch (const std::exception& problem) {
        fail(std::string("The update could not be put in place: ") + problem.what());
        return;
    }
    std::filesystem::remove_all(unpacked, error);
    std::filesystem::remove(zip, error);
    state_ = State::kInstalled;
}

} // namespace retricky::launcher
