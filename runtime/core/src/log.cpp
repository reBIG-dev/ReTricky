#include "retricky/core/log.h"

#include "retricky/core/crash_handler.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <mutex>

namespace retricky::core {

namespace {

constexpr std::size_t kRecentLineLimit = 200;

struct LogState {
    // Timed, so a crash report can give up on the lines rather than wait forever
    // if the crash happened while a message was being written.
    std::timed_mutex mutex;
    std::ofstream file;
    std::filesystem::path filePath;
    std::atomic<LogLevel> minimumLevel = LogLevel::Info;
    std::deque<std::string> recentLines;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
};

LogState& state() {
    static LogState instance;
    return instance;
}

const char* levelName(LogLevel level) {
    switch (level) {
    case LogLevel::Debug:
        return "debug";
    case LogLevel::Info:
        return "info";
    case LogLevel::Warning:
        return "warning";
    case LogLevel::Error:
        return "error";
    case LogLevel::Fatal:
        return "FATAL";
    }
    return "?";
}

// Seconds since the program started, e.g. "  12.345".
std::string timestamp(std::chrono::steady_clock::time_point start) {
    const auto elapsed = std::chrono::steady_clock::now() - start;
    const double seconds = std::chrono::duration<double>(elapsed).count();
    char text[32];
    std::snprintf(text, sizeof(text), "%8.3f", seconds);
    return text;
}

} // namespace

void logMessage(LogLevel level, std::string_view area, std::string_view message) {
    LogState& log = state();
    if (level < log.minimumLevel) {
        return;
    }
    std::lock_guard lock(log.mutex);

    std::string line = timestamp(log.start);
    line += " [";
    line += levelName(level);
    line += "] ";
    line += area;
    line += ": ";
    line += message;

    std::fprintf(stderr, "%s\n", line.c_str());
    if (log.file.is_open()) {
        log.file << line << '\n';
        log.file.flush(); // So nothing is lost if the game crashes right after.
    }

    log.recentLines.push_back(std::move(line));
    if (log.recentLines.size() > kRecentLineLimit) {
        log.recentLines.pop_front();
    }
}

void fatalError(std::string_view area, std::string_view message) {
    logMessage(LogLevel::Fatal, area, message);
    const std::filesystem::path report =
        writeCrashReport("Fatal error in " + std::string(area) + ": " + std::string(message));
    if (!report.empty()) {
        logMessage(LogLevel::Fatal, "log", "Crash report written to " + report.string());
    }
    std::fflush(stderr);
    // _Exit skips static destructors: other threads may still be using them.
    std::_Exit(EXIT_FAILURE);
}

bool openLogFile(const std::filesystem::path& path) {
    std::error_code ignored;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ignored);
    }
    LogState& log = state();
    std::lock_guard lock(log.mutex);
    log.file.close();
    log.file.open(path, std::ios::out | std::ios::trunc);
    log.filePath = log.file.is_open() ? path : std::filesystem::path();
    return log.file.is_open();
}

std::filesystem::path logFilePath() {
    LogState& log = state();
    std::lock_guard lock(log.mutex);
    return log.filePath;
}

void setMinimumLogLevel(LogLevel level) {
    state().minimumLevel = level;
}

bool isLogged(LogLevel level) {
    return level >= state().minimumLevel;
}

std::vector<std::string> recentLogLines() {
    LogState& log = state();
    std::unique_lock lock(log.mutex, std::chrono::seconds(1));
    if (!lock.owns_lock()) {
        return {"(the recent log lines could not be read)"};
    }
    return {log.recentLines.begin(), log.recentLines.end()};
}

std::string hex32(std::uint32_t value) {
    char text[16];
    std::snprintf(text, sizeof(text), "0x%08X", static_cast<unsigned>(value));
    return text;
}

} // namespace retricky::core
