// Logging for the whole runtime.
//
// Every message goes to the console (stderr) and, once openLogFile() has been
// called, to a log file. The most recent lines are also kept in memory so a
// crash report can include them.
//
// Each message has an "area" naming the part of the runtime that wrote it, for
// example "kernel" or "memory", so a log can be filtered with a text search.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace retricky::core {

enum class LogLevel { Debug, Info, Warning, Error, Fatal };

// Writes one message. Safe to call from any thread.
void logMessage(LogLevel level, std::string_view area, std::string_view message);

inline void logDebug(std::string_view area, std::string_view message) {
    logMessage(LogLevel::Debug, area, message);
}
inline void logInfo(std::string_view area, std::string_view message) {
    logMessage(LogLevel::Info, area, message);
}
inline void logWarning(std::string_view area, std::string_view message) {
    logMessage(LogLevel::Warning, area, message);
}
inline void logError(std::string_view area, std::string_view message) {
    logMessage(LogLevel::Error, area, message);
}

// Logs the message, writes a crash report (see crash_handler.h) and ends the
// program. Used when the game asks for something the runtime cannot do yet:
// stopping with a clear message is better than carrying on with wrong results.
[[noreturn]] void fatalError(std::string_view area, std::string_view message);

// Starts copying every message to this file, replacing any earlier contents.
// Creates the folder if needed. Returns false if the file cannot be opened.
bool openLogFile(const std::filesystem::path& path);

// The log file in use, or an empty path if there is none.
std::filesystem::path logFilePath();

// Messages below this level are dropped. The default is Info.
void setMinimumLogLevel(LogLevel level);

// Whether messages of this level are kept. Lets code that runs very often
// skip the work of putting together a message nobody will see.
bool isLogged(LogLevel level);

// The last lines written, oldest first (at most 200).
std::vector<std::string> recentLogLines();

// Formats a number as 0x followed by 8 hexadecimal digits, e.g. 0x00154218.
std::string hex32(std::uint32_t value);

} // namespace retricky::core
