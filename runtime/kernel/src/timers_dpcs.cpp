// Kernel timers and deferred procedure calls (DPCs).
//
// A DPC is a routine the game (or one of its Xbox libraries) asks the kernel
// to run "soon", outside any game thread; a kernel timer can queue one when it
// expires. ReTricky runs both on one kernel service thread: it sleeps until
// the next timer is due or a DPC is queued, then takes the guest CPU, as an
// interrupt would on the console, and runs them.
//
// One difference from the console: a DPC queued by a game thread runs when the
// service thread gets its turn on the CPU, not before that game thread
// continues. Nothing so far depends on the console's exact order.

#include "guest_cpu.h"
#include "kernel_context.h"
#include "kernel_functions.h"
#include "objects.h"
#include "threads.h"
#include "time_keeping.h"

#include "retricky/core/log.h"
#include "retricky/kernel/guest_registers.h"

#include <chrono>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <optional>

namespace retricky::kernel {

namespace {

using Clock = std::chrono::steady_clock;

// KDPC fields.
constexpr std::uint32_t kDpcSize = 0x1C;
constexpr std::uint16_t kDpcType = 0x13;
constexpr std::uint32_t kDpcInsertedOffset = 0x02;
constexpr std::uint32_t kDpcRoutineOffset = 0x0C;
constexpr std::uint32_t kDpcContextOffset = 0x10;
constexpr std::uint32_t kDpcArgument1Offset = 0x14;
constexpr std::uint32_t kDpcArgument2Offset = 0x18;

// KTIMER fields, after its dispatcher header.
constexpr std::uint32_t kTimerSize = 0x28;
constexpr std::uint32_t kTimerDueTimeOffset = 0x10;
constexpr std::uint32_t kTimerDpcOffset = 0x20;
constexpr std::uint32_t kTimerPeriodOffset = 0x24;

struct ArmedTimer {
    Clock::time_point due;
    std::uint32_t periodMilliseconds = 0;
    std::uint32_t dpc = 0;
};

// Only touched while holding the guest CPU.
std::map<std::uint32_t, ArmedTimer> g_timers;
std::deque<std::uint32_t> g_dpcQueue;

// Tells the service thread when to wake. Protected by g_serviceMutex.
std::mutex g_serviceMutex;
std::condition_variable g_serviceWake;
bool g_serviceStarted = false;
bool g_workQueued = false;
std::optional<Clock::time_point> g_nextDue;

// Recomputes when the next timer is due and wakes the service thread.
// Called while holding the guest CPU, after changing timers or the DPC queue.
void wakeServiceThread(bool workQueued);

void fireDueTimers() {
    const auto now = Clock::now();
    for (auto it = g_timers.begin(); it != g_timers.end();) {
        const std::uint32_t timer = it->first;

        ArmedTimer& armed = it->second;
        if (armed.due > now) {
            ++it;
            continue;
        }

        setSignalState(timer, 1);
        if (armed.dpc != 0 && memory().read8(armed.dpc + kDpcInsertedOffset) == 0) {
            const std::uint64_t time = interruptTime();
            memory().write8(armed.dpc + kDpcInsertedOffset, 1);
            memory().write32(armed.dpc + kDpcArgument1Offset, static_cast<std::uint32_t>(time));
            memory().write32(armed.dpc + kDpcArgument2Offset,
                             static_cast<std::uint32_t>(time >> 32));
            g_dpcQueue.push_back(armed.dpc);
        }

        if (armed.periodMilliseconds != 0) {
            armed.due += std::chrono::milliseconds(armed.periodMilliseconds);
            ++it;
        } else {
            it = g_timers.erase(it);
        }
    }
}

void runQueuedDpcs() {
    while (!g_dpcQueue.empty()) {
        const std::uint32_t dpc = g_dpcQueue.front();
        g_dpcQueue.pop_front();
        memory().write8(dpc + kDpcInsertedOffset, 0);
        // DeferredRoutine(dpc, context, argument 1, argument 2)
        const std::uint32_t arguments[4] = {dpc, memory().read32(dpc + kDpcContextOffset),
                                            memory().read32(dpc + kDpcArgument1Offset),
                                            memory().read32(dpc + kDpcArgument2Offset)};
        retricky_call_guest_function(memory().read32(dpc + kDpcRoutineOffset), arguments, 4);
    }
}

void serviceLoop() {
    while (true) {
        {
            std::unique_lock lock(g_serviceMutex);
            const auto ready = [] { return g_workQueued; };
            if (g_nextDue) {
                g_serviceWake.wait_until(lock, *g_nextDue, ready);
            } else {
                g_serviceWake.wait(lock, ready);
            }

            g_workQueued = false;
        }

        guest_cpu::Hold cpu;

        // DPCs run at dispatch level: no thread switch while they run.
        memory().write8(currentPcr() + kPcrIrqlOffset, kDispatchLevel);
        fireDueTimers();
        runQueuedDpcs();
        memory().write8(currentPcr() + kPcrIrqlOffset, kPassiveLevel);
        wakeServiceThread(false);
    }
}

void wakeServiceThread(bool workQueued) {
    std::optional<Clock::time_point> nextDue;
    for (const auto& [timer, armed] : g_timers) {
        if (!nextDue || armed.due < *nextDue) {
            nextDue = armed.due;
        }
    }

    bool start = false;
    {
        std::lock_guard lock(g_serviceMutex);
        g_nextDue = nextDue;
        g_workQueued = g_workQueued || workQueued;
        start = !g_serviceStarted;
        g_serviceStarted = true;
    }

    if (start) {
        startServiceThread("timers and DPCs", serviceLoop);
    }

    g_serviceWake.notify_all();
}

std::uint64_t setTimer(std::uint32_t timer, std::uint32_t dueLow, std::uint32_t dueHigh,
                       std::uint32_t periodMilliseconds, std::uint32_t dpc) {
    const bool wasSet = g_timers.count(timer) != 0;

    // Negative: 100 ns units from now. Positive: an absolute system time.
    auto units = static_cast<std::int64_t>((std::uint64_t(dueHigh) << 32) | dueLow);
    if (units > 0) {
        units = std::min<std::int64_t>(static_cast<std::int64_t>(systemTime()) - units, 0);
    }
    ArmedTimer armed;
    armed.due = Clock::now() + std::chrono::nanoseconds(-units * 100);
    armed.periodMilliseconds = periodMilliseconds;
    armed.dpc = dpc;
    g_timers[timer] = armed;

    memory().write32(timer + kSignalStateOffset, 0);
    memory().write32(timer + kTimerDueTimeOffset, dueLow);
    memory().write32(timer + kTimerDueTimeOffset + 4, dueHigh);
    memory().write32(timer + kTimerDpcOffset, dpc);
    memory().write32(timer + kTimerPeriodOffset, periodMilliseconds);
    wakeServiceThread(false);
    return wasSet ? 1 : 0;
}

} // namespace

// ---- DPCs ----

std::uint64_t KeInitializeDpc(KernelCall& call) {
    const std::uint32_t dpc = call.argument(0);
    memory().fill(dpc, kDpcSize, 0);
    memory().write16(dpc, kDpcType);
    memory().write32(dpc + kDpcRoutineOffset, call.argument(1));
    memory().write32(dpc + kDpcContextOffset, call.argument(2));
    return 0;
}

std::uint64_t KeInsertQueueDpc(KernelCall& call) {
    const std::uint32_t dpc = call.argument(0);
    if (memory().read8(dpc + kDpcInsertedOffset) != 0) {
        return 0; // FALSE: already queued.
    }
    memory().write8(dpc + kDpcInsertedOffset, 1);
    memory().write32(dpc + kDpcArgument1Offset, call.argument(1));
    memory().write32(dpc + kDpcArgument2Offset, call.argument(2));
    g_dpcQueue.push_back(dpc);
    wakeServiceThread(true);
    return 1;
}

std::uint64_t KeRemoveQueueDpc(KernelCall& call) {
    const std::uint32_t dpc = call.argument(0);
    if (memory().read8(dpc + kDpcInsertedOffset) == 0) {
        return 0;
    }
    std::erase(g_dpcQueue, dpc);
    memory().write8(dpc + kDpcInsertedOffset, 0);
    return 1;
}

// ---- Timers ----

std::uint64_t KeInitializeTimerEx(KernelCall& call) {
    // (timer, type): type 0 is a notification timer, 1 a synchronization timer.
    const std::uint32_t timer = call.argument(0);
    memory().fill(timer, kTimerSize, 0);
    memory().write8(
        timer, static_cast<std::uint8_t>(object_type::kNotificationTimer + (call.argument(1) & 1)));
    memory().write8(timer + 2, kTimerSize / 4);
    return 0;
}

std::uint64_t KeSetTimer(KernelCall& call) {
    // (timer, due time low, due time high, dpc)
    return setTimer(call.argument(0), call.argument(1), call.argument(2), 0, call.argument(3));
}

std::uint64_t KeSetTimerEx(KernelCall& call) {
    // (timer, due time low, due time high, period in milliseconds, dpc)
    return setTimer(call.argument(0), call.argument(1), call.argument(2), call.argument(3),
                    call.argument(4));
}

std::uint64_t KeCancelTimer(KernelCall& call) {
    const bool wasSet = g_timers.erase(call.argument(0)) != 0;
    wakeServiceThread(false);
    return wasSet ? 1 : 0;
}

} // namespace retricky::kernel
