#include "guest_cpu.h"

#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/kernel.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>

namespace retricky::kernel::guest_cpu {

namespace {

// How long a thread may keep the CPU while others are waiting. The Xbox
// kernel's time slice was a few tens of milliseconds; a shorter one keeps
// waiting threads (audio, loading) responsive on a fast PC.
constexpr auto kTimeSlice = std::chrono::milliseconds(2);

// A ticket queue: each thread takes the next number and waits until it is
// served, so every waiting thread gets its turn in order.
std::mutex g_mutex;
std::condition_variable g_turnChanged;
std::uint64_t g_nextTicket = 0;
std::uint64_t g_nowServing = 0;
std::chrono::steady_clock::time_point g_sliceStart;

} // namespace

void acquire() {
    std::unique_lock lock(g_mutex);
    const std::uint64_t ticket = g_nextTicket++;
    // Tells the running thread that someone is waiting (see yieldIfTimeSliceOver).
    retricky_set_preempt_request(1);
    g_turnChanged.wait(lock, [ticket] { return g_nowServing == ticket; });
    g_sliceStart = std::chrono::steady_clock::now();
    retricky_set_preempt_request(g_nextTicket != g_nowServing + 1 ? 1 : 0);
}

void release() {
    {
        std::lock_guard lock(g_mutex);
        ++g_nowServing;
    }
    g_turnChanged.notify_all();
}

void yieldIfTimeSliceOver() {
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

} // namespace retricky::kernel
