#include "time_keeping.h"

#include "host_thread.h"
#include "kernel_context.h"

#include <chrono>
#include <thread>

namespace retricky::kernel {

namespace {

const auto g_startTime = std::chrono::steady_clock::now();

// Seconds between 1601-01-01 (the kernel's epoch) and 1970-01-01 (the host's).
constexpr std::uint64_t kSecondsFrom1601To1970 = 11644473600ull;

} // namespace

std::uint64_t systemTime() {
    const auto sinceEpoch = std::chrono::system_clock::now().time_since_epoch();
    const auto units =
        std::chrono::duration_cast<std::chrono::nanoseconds>(sinceEpoch).count() / 100;
    return static_cast<std::uint64_t>(units) + kSecondsFrom1601To1970 * 10'000'000ull;
}

std::uint64_t interruptTime() {
    const auto elapsed = std::chrono::steady_clock::now() - g_startTime;
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count() / 100);
}

void startTickThread(std::uint32_t tickCountAddress) {
    startHostThread([tickCountAddress] {
        while (true) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            const auto milliseconds = interruptTime() / 10'000;
            // A single aligned 32-bit store, which the game reads without a lock,
            // as it did on the console.
            if (tickCountAddress != 0) {
                memory().write32(tickCountAddress, static_cast<std::uint32_t>(milliseconds));
            }
        }
    });
}

} // namespace retricky::kernel
