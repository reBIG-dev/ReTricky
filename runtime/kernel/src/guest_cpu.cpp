#include "guest_cpu.h"

#include "thread_report.h"

#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/kernel.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>

namespace retricky::kernel::guest_cpu {

namespace {

// How long a thread may keep the CPU while others are waiting. The Xbox
// kernel's time slice was a few tens of milliseconds; a shorter one keeps
// waiting threads (audio, loading) responsive on a fast PC.
constexpr auto kTimeSlice = std::chrono::milliseconds(2);

using Clock = std::chrono::steady_clock;

// A ticket queue: each thread takes the next number and waits until it is
// served, so every waiting thread gets its turn in order.
std::mutex g_mutex;
std::condition_variable g_turnChanged;
std::uint64_t g_nextTicket = 0;
std::uint64_t g_nowServing = 0;
Clock::time_point g_sliceStart;

// For the log: since when a thread has been waiting behind the one running,
// and for each game thread, the longest it kept others waiting since
// takeLongestCpuHold() was last called. Guarded by g_mutex.
Clock::time_point g_waitingSince;
struct LongestHold {
    Clock::duration time{};
    std::string_view kernelFunction; // Empty: game code.
};
constexpr std::uint32_t kMostThreads = 64;
std::array<LongestHold, kMostThreads> g_longestHolds;

// How long this thread has been without the CPU, and since when.
thread_local CpuWaits t_waits;
thread_local bool t_released = false;
thread_local Clock::time_point t_releasedAt;

} // namespace

void acquire() {
    const Clock::time_point askedAt = Clock::now();
    std::unique_lock lock(g_mutex);
    const std::uint64_t ticket = g_nextTicket++;
    if (ticket == g_nowServing + 1) {
        g_waitingSince = askedAt; // The first thread waiting behind the running one.
    }
    // Tells the running thread that someone is waiting (see yieldIfTimeSliceOver).
    retricky_set_preempt_request(1);
    g_turnChanged.wait(lock, [ticket] { return g_nowServing == ticket; });
    const Clock::time_point now = Clock::now();
    g_sliceStart = now;
    retricky_set_preempt_request(g_nextTicket != g_nowServing + 1 ? 1 : 0);

    t_waits.waitingForTurn += now - askedAt;
    if (t_released) {
        t_waits.withoutCpu += now - t_releasedAt;
        t_released = false;
    }
}

void release() {
    const Clock::time_point now = Clock::now();
    {
        std::lock_guard lock(g_mutex);

        const bool othersWaiting = g_nextTicket != g_nowServing + 1;
        if (othersWaiting) {
            const Clock::duration keptWaiting = now - std::max(g_sliceStart, g_waitingSince);
            const std::uint32_t thread = thread_report::currentThreadNumber();
            if (thread < kMostThreads && keptWaiting > g_longestHolds[thread].time) {
                g_longestHolds[thread] = {keptWaiting, thread_report::currentKernelFunction()};
            }
        }

        ++g_nowServing;
    }

    g_turnChanged.notify_all();
    t_released = true;
    t_releasedAt = now;
}

void yieldIfTimeSliceOver() {
    // While another thread waits, this is called at every loop of the game's
    // code, and asking for the time and the lock each time would slow the game
    // down. Loops are short, so only one call in 16 looks. Only the thread
    // that has the CPU gets here, so the count needs no lock.
    constexpr std::uint32_t kLoopsPerLook = 16;

    static std::uint32_t loops = 0;
    if (++loops % kLoopsPerLook != 0) {
        return;
    }

    {
        std::lock_guard lock(g_mutex);
        const bool othersWaiting = g_nextTicket != g_nowServing + 1;
        if (!othersWaiting) {
            retricky_set_preempt_request(0);
            return;
        }

        if (std::chrono::steady_clock::now() - g_sliceStart < kTimeSlice) {
            return;
        }
    }

    release();
    acquire();
}

} // namespace retricky::kernel::guest_cpu

namespace retricky::kernel {

OtherGameThreadsMayRun::OtherGameThreadsMayRun() {
    guest_cpu::release();
}

OtherGameThreadsMayRun::~OtherGameThreadsMayRun() {
    guest_cpu::acquire();
}

CpuWaits cpuWaitsOfThisThread() {
    return guest_cpu::t_waits;
}

std::string takeLongestCpuHold() {
    using guest_cpu::g_longestHolds;
    std::lock_guard lock(guest_cpu::g_mutex);

    // The calling thread's own holds are left out: the question is what held
    // it up.
    const std::uint32_t caller = thread_report::currentThreadNumber();
    std::uint32_t longest = 0;
    for (std::uint32_t thread = 1; thread < guest_cpu::kMostThreads; ++thread) {
        if (thread != caller && g_longestHolds[thread].time > g_longestHolds[longest].time) {
            longest = thread;
        }
    }

    std::string text;
    if (longest != 0) {
        const auto milliseconds =
            std::chrono::duration_cast<std::chrono::milliseconds>(g_longestHolds[longest].time);
        const std::string_view function = g_longestHolds[longest].kernelFunction;
        text = "thread " + std::to_string(longest) + ", " + std::to_string(milliseconds.count()) +
               " ms in " + (function.empty() ? std::string("game code") : std::string(function));
    }

    g_longestHolds = {};
    return text;
}

} // namespace retricky::kernel
