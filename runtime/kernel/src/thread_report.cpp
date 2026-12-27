#include "thread_report.h"

#include "host_thread.h"

#include "retricky/core/log.h"

#include <array>
#include <atomic>
#include <chrono>
#include <string>
#include <thread>

namespace retricky::kernel::thread_report {

namespace {

using Clock = std::chrono::steady_clock;

constexpr auto kReportInterval = std::chrono::seconds(10);

// Enough for the game's threads (it starts five).
constexpr std::size_t kMaxThreads = 16;

// What one game thread is doing. Written by that thread, read by the report.
struct Activity {
    std::atomic<std::uint32_t> id{0}; // 0: slot not in use.
    std::atomic<const KernelExport*> kernelFunction{nullptr};
    std::atomic<std::int64_t> kernelFunctionSince{0}; // Clock ticks.
    std::atomic<std::uint64_t> kernelCalls{0};
    std::atomic<std::uint32_t> lastLoop{0};
    std::atomic<std::uint64_t> loopsSeen{0};
};

std::array<Activity, kMaxThreads> activities;
thread_local Activity* t_activity = nullptr;

std::int64_t now() {
    return Clock::now().time_since_epoch().count();
}

std::string describe(const Activity& activity, std::uint64_t newKernelCalls,
                     std::uint64_t newLoops) {
    std::string text = "Thread " + std::to_string(activity.id.load()) + ": ";
    if (const KernelExport* function = activity.kernelFunction.load()) {
        const auto waited = Clock::duration(now() - activity.kernelFunctionSince.load());
        text +=
            "in " + std::string(function->name) + " for " +
            std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(waited).count()) +
            " ms";
    } else {
        text += "running game code";
    }

    text += "; " + std::to_string(newKernelCalls) + " kernel calls and " +
            std::to_string(newLoops) + " loop checks since the last report";
    if (const std::uint32_t loop = activity.lastLoop.load()) {
        text += ", last loop at " + core::hex32(loop);
    }

    return text;
}

void writeReports() {
    std::array<std::uint64_t, kMaxThreads> kernelCallsBefore{};
    std::array<std::uint64_t, kMaxThreads> loopsBefore{};
    for (;;) {
        std::this_thread::sleep_for(kReportInterval);

        for (std::size_t slot = 0; slot < kMaxThreads; ++slot) {
            const Activity& activity = activities[slot];
            if (activity.id.load() == 0) {
                continue;
            }

            const std::uint64_t kernelCalls = activity.kernelCalls.load();
            const std::uint64_t loops = activity.loopsSeen.load();
            core::logInfo("threads", describe(activity, kernelCalls - kernelCallsBefore[slot],
                                              loops - loopsBefore[slot]));
            kernelCallsBefore[slot] = kernelCalls;
            loopsBefore[slot] = loops;
        }
    }
}

} // namespace

void start() {
    startHostThread(writeReports);
}

void threadStarted(std::uint32_t id) {
    for (Activity& activity : activities) {
        std::uint32_t free = 0;
        if (activity.id.compare_exchange_strong(free, id)) {
            activity.kernelFunction = nullptr;
            activity.kernelCalls = 0;
            activity.lastLoop = 0;
            activity.loopsSeen = 0;
            t_activity = &activity;
            return;
        }
    }
}

void threadEnded() {
    if (t_activity != nullptr) {
        t_activity->id = 0;
        t_activity = nullptr;
    }
}

void enteringKernelFunction(const KernelExport& function) {
    if (t_activity != nullptr) {
        t_activity->kernelFunctionSince = now();
        t_activity->kernelFunction = &function;
        t_activity->kernelCalls.fetch_add(1, std::memory_order_relaxed);
    }
}

void leftKernelFunction() {
    if (t_activity != nullptr) {
        t_activity->kernelFunction = nullptr;
    }
}

std::uint32_t currentThreadNumber() {
    return t_activity != nullptr ? t_activity->id.load() : 0;
}

std::string_view currentKernelFunction() {
    if (t_activity == nullptr) {
        return {};
    }
    const KernelExport* function = t_activity->kernelFunction.load();
    return function != nullptr ? function->name : std::string_view();
}

void inLoop(std::uint32_t address) {
    if (t_activity != nullptr) {
        t_activity->lastLoop.store(address, std::memory_order_relaxed);
        // Only this thread changes the count, so a plain add will do, which is
        // much quicker than one that keeps other threads out.
        t_activity->loopsSeen.store(t_activity->loopsSeen.load(std::memory_order_relaxed) + 1,
                                    std::memory_order_relaxed);
    }
}

} // namespace retricky::kernel::thread_report
