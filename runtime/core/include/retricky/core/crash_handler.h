// Crash reports.
//
// When the game crashes, or stops on a fatal error, a text file is written with
// what went wrong, the state of the translated game code and the last log lines.
// The launcher will attach these files to bug reports.
//
// Writing a report from inside a crash cannot be made fully reliable (the crash
// may have damaged the program's memory), so this is best effort: if writing the
// report fails, the program still ends as it would have without it.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace retricky::core {

// Adds extra details to a crash report, for example the game's CPU registers.
using CrashDetailsWriter = void (*)(std::string& report);

// Catches crashes for the rest of the program's life and writes a report into
// reportFolder for each. extraDetails may be null.
void installCrashHandler(const std::filesystem::path& reportFolder,
                         CrashDetailsWriter extraDetails);

// Writes a report now, for example for a fatal error. Returns the file written,
// or an empty path if no report folder is set or the file could not be written.
std::filesystem::path writeCrashReport(std::string_view reason);

} // namespace retricky::core
