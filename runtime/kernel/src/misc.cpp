// Kernel functions for time, strings, debugging and the console itself.

#include "kernel_context.h"
#include "kernel_functions.h"
#include "time_keeping.h"

#include "retricky/core/log.h"

#include <cctype>
#include <chrono>
#include <cstdlib>
#include <string>
#include <thread>

namespace retricky::kernel {

namespace {

// Reads a zero-terminated string from guest memory (at most limit characters).
std::string readGuestString(std::uint32_t address, std::uint32_t limit = 1024) {
    std::string text;
    for (std::uint32_t i = 0; i < limit; ++i) {
        const char c = static_cast<char>(memory().read8(address + i));
        if (c == '\0') {
            break;
        }
        text += c;
    }
    return text;
}

// Days from 1601-01-01 to the given date (proleptic Gregorian calendar).
std::int64_t daysSince1601(std::int64_t year, std::int64_t month, std::int64_t day) {
    // Counts from 1 March so the leap day falls at the end of a year.
    year -= month <= 2 ? 1 : 0;
    const std::int64_t era = year / 400;
    const std::int64_t yearOfEra = year - era * 400;
    const std::int64_t dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const std::int64_t dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
    const std::int64_t daysFrom0000 = era * 146097 + dayOfEra;
    constexpr std::int64_t kDaysFrom0000To1601 = 584694; // Same formula for 1601-01-01.
    return daysFrom0000 - kDaysFrom0000To1601;
}

} // namespace

// ---- Time ----

std::uint64_t KeQuerySystemTime(KernelCall& call) {
    const std::uint64_t now = systemTime();
    memory().write32(call.argument(0), static_cast<std::uint32_t>(now));
    memory().write32(call.argument(0) + 4, static_cast<std::uint32_t>(now >> 32));
    return 0;
}

std::uint64_t KeQueryInterruptTime(KernelCall&) {
    return interruptTime();
}

std::uint64_t KeStallExecutionProcessor(KernelCall& call) {
    // A busy wait of a few microseconds, used when talking to hardware.
    std::this_thread::sleep_for(std::chrono::microseconds(call.argument(0)));
    return 0;
}

// TIME_FIELDS: year, month, day, hour, minute, second, milliseconds, weekday,
// each a 16-bit value.
std::uint64_t RtlTimeToTimeFields(KernelCall& call) {
    const std::uint32_t time = call.argument(0);
    const std::uint32_t fields = call.argument(1);
    const std::uint64_t units =
        memory().read32(time) | (std::uint64_t(memory().read32(time + 4)) << 32);

    const std::int64_t totalMilliseconds = static_cast<std::int64_t>(units / 10'000);
    std::int64_t days = totalMilliseconds / 86'400'000;
    const std::int64_t millisecondOfDay = totalMilliseconds % 86'400'000;

    // 1601-01-01 was a Monday (weekday 1, counting Sunday as 0).
    const std::int64_t weekday = (days + 1) % 7;

    // Find the year and month by counting forward from 1601.
    std::int64_t year = 1601 + days / 366;
    while (daysSince1601(year + 1, 1, 1) <= days) {
        ++year;
    }
    days -= daysSince1601(year, 1, 1);
    std::int64_t month = 1;
    while (month < 12 && daysSince1601(year, month + 1, 1) - daysSince1601(year, 1, 1) <= days) {
        ++month;
    }
    const std::int64_t day = days - (daysSince1601(year, month, 1) - daysSince1601(year, 1, 1)) + 1;

    const std::int64_t values[8] = {year,
                                    month,
                                    day,
                                    millisecondOfDay / 3'600'000,
                                    millisecondOfDay / 60'000 % 60,
                                    millisecondOfDay / 1000 % 60,
                                    millisecondOfDay % 1000,
                                    weekday};
    for (std::uint32_t i = 0; i < 8; ++i) {
        memory().write16(fields + 2 * i, static_cast<std::uint16_t>(values[i]));
    }
    return 0;
}

std::uint64_t RtlTimeFieldsToTime(KernelCall& call) {
    const std::uint32_t fields = call.argument(0);
    const std::uint32_t timeOut = call.argument(1);
    auto field = [&](std::uint32_t index) {
        return static_cast<std::int64_t>(memory().read16(fields + 2 * index));
    };
    const std::int64_t days = daysSince1601(field(0), field(1), field(2));
    const std::int64_t milliseconds =
        ((days * 24 + field(3)) * 60 + field(4)) * 60'000 + field(5) * 1000 + field(6);
    const auto units = static_cast<std::uint64_t>(milliseconds) * 10'000;
    memory().write32(timeOut, static_cast<std::uint32_t>(units));
    memory().write32(timeOut + 4, static_cast<std::uint32_t>(units >> 32));
    return 1; // TRUE: the fields were valid.
}

// ---- Strings and memory ----

// ANSI_STRING: 16-bit length, 16-bit capacity, address of the characters.
std::uint64_t RtlInitAnsiString(KernelCall& call) {
    const std::uint32_t destination = call.argument(0);
    const std::uint32_t source = call.argument(1);
    const auto length =
        static_cast<std::uint16_t>(source != 0 ? readGuestString(source).size() : 0);
    memory().write16(destination, length);
    memory().write16(destination + 2, static_cast<std::uint16_t>(source != 0 ? length + 1 : 0));
    memory().write32(destination + 4, source);
    return 0;
}

std::uint64_t RtlEqualString(KernelCall& call) {
    const std::uint32_t first = call.argument(0);
    const std::uint32_t second = call.argument(1);
    const bool ignoreCase = (call.argument(2) & 0xFF) != 0;

    const std::uint16_t length = memory().read16(first);
    if (length != memory().read16(second)) {
        return 0;
    }

    const std::uint32_t a = memory().read32(first + 4);
    const std::uint32_t b = memory().read32(second + 4);
    for (std::uint32_t i = 0; i < length; ++i) {
        char x = static_cast<char>(memory().read8(a + i));
        char y = static_cast<char>(memory().read8(b + i));
        if (ignoreCase) {
            x = static_cast<char>(std::toupper(static_cast<unsigned char>(x)));
            y = static_cast<char>(std::toupper(static_cast<unsigned char>(y)));
        }

        if (x != y) {
            return 0;
        }
    }

    return 1;
}

std::uint64_t RtlCompareMemoryUlong(KernelCall& call) {
    // Returns how many bytes from the start match the 32-bit pattern.
    const std::uint32_t source = call.argument(0);
    const std::uint32_t length = call.argument(1) & ~3u;
    const std::uint32_t pattern = call.argument(2);
    std::uint32_t matched = 0;
    while (matched < length && memory().read32(source + matched) == pattern) {
        matched += 4;
    }
    return matched;
}

std::uint64_t RtlNtStatusToDosError(KernelCall& call) {
    // The few status codes ReTricky returns, as Windows error numbers.
    switch (call.argument(0)) {
    case status::kSuccess:
        return 0; // ERROR_SUCCESS
    case status::kTimeout:
        return 1460; // ERROR_TIMEOUT
    case status::kPending:
        return 997; // ERROR_IO_PENDING
    case status::kInvalidHandle:
        return 6; // ERROR_INVALID_HANDLE
    case status::kInvalidParameter:
        return 87; // ERROR_INVALID_PARAMETER
    case status::kNoMemory:
        return 8;    // ERROR_NOT_ENOUGH_MEMORY
    case 0xC0000034: // STATUS_OBJECT_NAME_NOT_FOUND
        return 2;    // ERROR_FILE_NOT_FOUND
    case 0xC000003A: // STATUS_OBJECT_PATH_NOT_FOUND
        return 3;    // ERROR_PATH_NOT_FOUND
    default:
        return 317; // ERROR_MR_MID_NOT_FOUND: no matching error
    }
}

// ---- Debugging and the console ----

std::uint64_t DbgPrint(KernelCall& call) {
    // Logs the format string as it is; the values it refers to are not filled in.
    core::logInfo("game", readGuestString(call.argument(0)));
    return 0;
}

std::uint64_t KeBugCheck(KernelCall& call) {
    core::fatalError("kernel", "The game stopped itself with bug check code " +
                                   core::hex32(call.argument(0)));
}

std::uint64_t HalReturnToFirmware(KernelCall& call) {
    // The game asks to reboot or return to the dashboard: that means quitting.
    core::logInfo("kernel", "The game asked to leave (reason " + std::to_string(call.argument(0)) +
                                "). Exiting.");
    std::exit(0);
}

std::uint64_t HalInitiateShutdown(KernelCall&) {
    core::logInfo("kernel", "The game asked to shut down. Exiting.");
    std::exit(0);
}

std::uint64_t HalIsResetOrShutdownPending(KernelCall&) {
    return 0;
}

std::uint64_t HalRegisterShutdownNotification(KernelCall&) {
    return 0; // Nothing to notify: quitting ends the process.
}

std::uint64_t XeLoadSection(KernelCall&) {
    // Every section is loaded when the game starts (see xbe_loader.h).
    return status::kSuccess;
}

std::uint64_t XeUnloadSection(KernelCall&) {
    return status::kSuccess;
}

} // namespace retricky::kernel
