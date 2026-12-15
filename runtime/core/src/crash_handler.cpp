#include "retricky/core/crash_handler.h"

#include "retricky/core/build_info.h"
#include "retricky/core/log.h"

#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <signal.h>
#include <unistd.h>
#endif

namespace retricky::core {

namespace {

std::filesystem::path g_reportFolder;
CrashDetailsWriter g_extraDetails = nullptr;

// Set while a report is being written, so a crash inside the report writer
// does not try to write another one.
std::atomic<bool> g_writingReport{false};

// Local date and time, for the report text ("2026-12-14 23:41:07") and its
// file name ("2026-12-14_23-41-07").
std::string localTime(const char* format) {
    const std::time_t now = std::time(nullptr);
    std::tm parts{};
#if defined(_WIN32)
    localtime_s(&parts, &now);
#else
    localtime_r(&now, &parts);
#endif
    char text[64];
    std::strftime(text, sizeof(text), format, &parts);
    return text;
}

#if defined(_WIN32)

const char* exceptionName(DWORD code) {
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION:
        return "access violation (bad memory access)";
    case EXCEPTION_ILLEGAL_INSTRUCTION:
        return "illegal instruction";
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
        return "integer division by zero";
    case EXCEPTION_STACK_OVERFLOW:
        return "stack overflow";
    case EXCEPTION_BREAKPOINT:
        return "breakpoint";
    default:
        return "unknown exception";
    }
}

LONG WINAPI onUnhandledException(EXCEPTION_POINTERS* exception) {
    const EXCEPTION_RECORD& record = *exception->ExceptionRecord;
    char reason[256];
    std::snprintf(reason, sizeof(reason), "Crash: %s (code 0x%08lX) at host address %p",
                  exceptionName(record.ExceptionCode), record.ExceptionCode,
                  record.ExceptionAddress);
    std::string text = reason;
    if (record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record.NumberParameters >= 2) {
        std::snprintf(reason, sizeof(reason), ", %s host address 0x%llX",
                      record.ExceptionInformation[0] == 1 ? "writing" : "reading",
                      static_cast<unsigned long long>(record.ExceptionInformation[1]));
        text += reason;
    }
    writeCrashReport(text);
    return EXCEPTION_CONTINUE_SEARCH; // Let Windows end the program as usual.
}

void installPlatformHandler() {
    SetUnhandledExceptionFilter(onUnhandledException);
}

#else

const char* signalName(int signalNumber) {
    switch (signalNumber) {
    case SIGSEGV:
        return "segmentation fault (bad memory access)";
    case SIGBUS:
        return "bus error (bad memory access)";
    case SIGILL:
        return "illegal instruction";
    case SIGFPE:
        return "arithmetic error";
    case SIGABRT:
        return "abort";
    default:
        return "unknown signal";
    }
}

void onSignal(int signalNumber, siginfo_t* info, void*) {
    char reason[256];
    std::snprintf(reason, sizeof(reason), "Crash: %s (signal %d) at host address %p",
                  signalName(signalNumber), signalNumber, info ? info->si_addr : nullptr);
    writeCrashReport(reason);

    // Put the default action back and raise the signal again, so the program
    // ends the way it would have without this handler.
    std::signal(signalNumber, SIG_DFL);
    raise(signalNumber);
}

void installPlatformHandler() {
    // The handler runs on its own stack, so a stack overflow can still be reported.
    static char alternateStack[64 * 1024];
    stack_t stack{};
    stack.ss_sp = alternateStack;
    stack.ss_size = sizeof(alternateStack);
    sigaltstack(&stack, nullptr);

    struct sigaction action = {};
    action.sa_sigaction = onSignal;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&action.sa_mask);
    for (int signalNumber : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) {
        sigaction(signalNumber, &action, nullptr);
    }
}

#endif

} // namespace

void installCrashHandler(const std::filesystem::path& reportFolder,
                         CrashDetailsWriter extraDetails) {
    g_reportFolder = reportFolder;
    g_extraDetails = extraDetails;
    installPlatformHandler();
}

std::filesystem::path writeCrashReport(std::string_view reason) {
    if (g_reportFolder.empty() || g_writingReport.exchange(true)) {
        return {};
    }

    std::string report = "ReTricky crash report\n";
    report += "Time:     " + localTime("%Y-%m-%d %H:%M:%S") + "\n";
    report += "Version:  " + std::string(versionString()) + " (" + std::string(platformName()) +
              " " + std::string(architectureName()) + ", " + compilerDescription() + ")\n";
    report += "Reason:   " + std::string(reason) + "\n";
    if (g_extraDetails != nullptr) {
        report += "\n";
        g_extraDetails(report);
    }
    report += "\nRecent log lines:\n";
    for (const std::string& line : recentLogLines()) {
        report += line + "\n";
    }

    std::error_code ignored;
    std::filesystem::create_directories(g_reportFolder, ignored);
    const std::filesystem::path path =
        g_reportFolder / ("crash_" + localTime("%Y-%m-%d_%H-%M-%S") + ".txt");
    std::ofstream file(path, std::ios::out | std::ios::trunc);
    file << report;
    file.close();

    g_writingReport = false;
    return file ? path : std::filesystem::path();
}

} // namespace retricky::core
