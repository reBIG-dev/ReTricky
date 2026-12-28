#include "game_builder.h"

#include <algorithm>
#include <cstdlib>
#include <system_error>
#include <utility>

namespace retricky::launcher {

namespace {

// These names are the script's own (tools/lifter/build_game_code.py).
constexpr const char* kVersionFile = "game-code-version.txt";
#if defined(_WIN32)
constexpr const char* kLibrary = "game-code.dll";
#elif defined(__APPLE__)
constexpr const char* kLibrary = "game-code.dylib";
#else
constexpr const char* kLibrary = "game-code.so";
#endif

// The first line of a file, or "" if it cannot be read.
std::string readFirstLine(const std::filesystem::path& path) {
    std::ifstream file(path);
    std::string line;
    std::getline(file, line);
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    return line;
}

// A program that comes with the release, or the PC's own one if it does not.
// Windows and macOS have neither, so their releases always have both. Linux always
// has Python, so its releases have only the compiler.
std::string program(const std::filesystem::path& bundled, const char* otherwise) {
#if defined(_WIN32)
    (void)otherwise;
    return bundled.string() + ".exe";
#else
    return std::filesystem::exists(bundled) ? bundled.string() : otherwise;
#endif
}

} // namespace

GameBuilder::GameBuilder(std::filesystem::path folder, const std::filesystem::path& programFolder)
    : folder_(std::move(folder)), installer_(programFolder / "installer"),
      needed_(!codeIsCurrent()) {}

GameBuilder::~GameBuilder() {
    stopping_ = true;
    if (worker_.joinable()) {
        worker_.join();
    }
}

bool GameBuilder::codeIsCurrent() const {
    if (!std::filesystem::exists(installer_)) {
        return true; // A developer build: the code is in retricky.exe.
    }
    return std::filesystem::exists(folder_ / kLibrary) &&
           readFirstLine(folder_ / kVersionFile) == readFirstLine(installer_ / kVersionFile);
}

void GameBuilder::start() {
    if (state_ == State::kWorking) {
        return;
    }
    if (worker_.joinable()) {
        worker_.join();
    }
    percent_ = 0;
    problem_.clear();
    setMessage("Starting...");
    state_ = State::kWorking;
    worker_ = std::thread(&GameBuilder::run, this);
}

std::string GameBuilder::message() const {
    const std::lock_guard<std::mutex> lock(messageLock_);
    return message_;
}

void GameBuilder::setMessage(const std::string& text) {
    const std::lock_guard<std::mutex> lock(messageLock_);
    message_ = text;
}

SDL_Process* GameBuilder::startScript() const {
    const std::filesystem::path script = installer_ / "tools" / "lifter" / "build_game_code.py";
    const std::vector<std::string> arguments = {
        program(installer_ / "python" / "python", "python3"),
        // Python settings the PC may have are left out of it, and text is
        // UTF-8, so folders can have any name. -B: it writes no files of its own
        // beside the scripts, which would break the signature of a Mac app.
        "-E", "-s", "-u", "-B", "-X", "utf8", script.string(), "build", "--xbe",
        (folder_ / "game-data" / "default.xbe").string(), "--output", folder_.string(), "--work",
        (folder_ / "game-code.building").string(), "--lifter-dir", (installer_ / "lifter").string(),
        "--compiler", program(installer_ / "compiler" / "bin" / "clang", "cc")};
    std::vector<const char*> pointers;
    for (const std::string& argument : arguments) {
        pointers.push_back(argument.c_str());
    }
    pointers.push_back(nullptr);

    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, pointers.data());
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    // In the background: no console window opens. Programs started this way
    // give no exit code, so the script says itself whether it worked.
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    SDL_Process* process = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    return process;
}

void GameBuilder::readLine(const std::string& line) {
    // "progress <percent> <what it is doing>"
    const std::string progress = "progress ";
    const std::string error = "error ";
    if (line.rfind(progress, 0) == 0) {
        const std::size_t space = line.find(' ', progress.size());
        percent_ = std::clamp(std::atoi(line.c_str() + progress.size()), 0, 100);
        if (space != std::string::npos) {
            setMessage(line.substr(space + 1) + "...");
        }
    } else if (line.rfind(error, 0) == 0) {
        problem_ = line.substr(error.size());
    }
}

void GameBuilder::follow(SDL_Process* script, std::ofstream& log) {
    SDL_IOStream* output = SDL_GetProcessOutput(script);
    std::string line;
    while (output != nullptr) {
        char text[512];

        const std::size_t size = SDL_ReadIO(output, text, sizeof(text));
        if (size == 0) {
            if (SDL_GetIOStatus(output) != SDL_IO_STATUS_NOT_READY) {
                return; // The script has ended.
            }

            if (stopping_) {
                SDL_KillProcess(script, false);
                return;
            }

            SDL_Delay(50);
            continue;
        }

        log.write(text, static_cast<std::streamsize>(size));
        log.flush();
        for (std::size_t i = 0; i < size; ++i) {
            if (text[i] == '\n') {
                readLine(line);
                line.clear();
            } else if (text[i] != '\r') {
                line += text[i];
            }
        }
    }
}

void GameBuilder::run() {
    std::error_code ignored;
    std::filesystem::create_directories(folder_ / "logs", ignored);
    const std::filesystem::path logPath = folder_ / "logs" / "install.log";
    std::ofstream log(logPath, std::ios::trunc | std::ios::binary);

    SDL_Process* script = startScript();
    if (script == nullptr) {
#ifdef __linux__
        problem_ = "Python 3 could not be started. Install python3 with your system's software "
                   "manager";
#else
        problem_ = std::string("a part of ReTricky's installer folder could not be started (") +
                   SDL_GetError() + "). Download ReTricky again";
#endif
    } else {
        follow(script, log);
        SDL_DestroyProcess(script);
    }

    if (stopping_) {
        return;
    }

    needed_ = !codeIsCurrent();
    if (needed_) {
        if (problem_.empty()) {
            problem_ = "it stopped halfway";
        } else if (problem_.back() == '.') {
            problem_.pop_back();
        }

        log << "\nFailed: " << problem_ << "\n";
        setMessage("The game could not be built: " + problem_ + ". Details are in " +
                   logPath.string() + ".");
        state_ = State::kFailed;
        return;
    }

    setMessage("The game is installed. Ready to play.");
    state_ = State::kDone;
}

} // namespace retricky::launcher
