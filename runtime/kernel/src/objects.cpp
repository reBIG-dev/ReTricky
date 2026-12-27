#include "objects.h"

#include "guest_cpu.h"
#include "kernel_context.h"
#include "threads.h"
#include "time_keeping.h"

#include "retricky/core/log.h"

#include <condition_variable>
#include <mutex>

namespace retricky::kernel {

namespace {

// Waiting threads sleep on this until something they may be waiting for
// changes. A generation number counts the changes, so a change that happens
// between checking and sleeping is never missed.
std::mutex g_waitMutex;
std::condition_variable g_waitChanged;
std::uint64_t g_generation = 0;

constexpr std::uint32_t kStatusWait0 = 0;

bool isSignalled(std::uint32_t object) {
    return signalState(object) > 0;
}

// A satisfied wait uses up the signal of objects that release one waiter at a time.
void consumeSignal(std::uint32_t object) {
    switch (memory().read8(object)) {
    case object_type::kSynchronizationEvent:
    case object_type::kSynchronizationTimer:
        memory().write32(object + kSignalStateOffset, 0);
        break;
    case object_type::kSemaphore:
        memory().write32(object + kSignalStateOffset,
                         static_cast<std::uint32_t>(signalState(object) - 1));
        break;
    default:
        break; // Notification events, timers and threads stay signalled.
    }
}

} // namespace

std::uint32_t createHandle(std::uint32_t objectAddress) {
    KernelContext& kernel = context();
    const std::uint32_t handle = kernel.nextHandle;
    kernel.nextHandle += 4;
    kernel.handles[handle] = objectAddress;
    return handle;
}

std::uint32_t objectForHandle(std::uint32_t handle) {
    const auto found = context().handles.find(handle);
    return found == context().handles.end() ? 0 : found->second;
}

bool closeHandle(std::uint32_t handle) {
    return context().handles.erase(handle) != 0;
}

std::uint32_t allocateKernelObject(std::uint32_t size) {
    const auto address = context().physicalMemory.allocate(size, 16);
    if (!address) {
        core::fatalError("kernel",
                         "Out of kernel memory for a " + std::to_string(size) + "-byte object");
    }
    memory().commit(*address, size);
    memory().fill(*address, size, 0);
    return *address;
}

void setSignalState(std::uint32_t objectAddress, std::int32_t state) {
    memory().write32(objectAddress + kSignalStateOffset, static_cast<std::uint32_t>(state));
    notifyWaiters();
}

std::int32_t signalState(std::uint32_t objectAddress) {
    return static_cast<std::int32_t>(memory().read32(objectAddress + kSignalStateOffset));
}

void notifyWaiters() {
    {
        std::lock_guard lock(g_waitMutex);
        ++g_generation;
    }
    g_waitChanged.notify_all();
}

std::uint64_t waitGeneration() {
    std::lock_guard lock(g_waitMutex);
    return g_generation;
}

bool waitForChange(std::uint64_t generation, const Deadline& deadline) {
    if (deadline && std::chrono::steady_clock::now() >= *deadline) {
        return false;
    }
    guest_cpu::Release giveUpCpu;
    std::unique_lock lock(g_waitMutex);
    const auto changed = [generation] { return g_generation != generation; };
    if (deadline) {
        return g_waitChanged.wait_until(lock, *deadline, changed);
    }
    g_waitChanged.wait(lock, changed);
    return true;
}

Deadline deadlineFromTimeout(std::uint32_t timeoutAddress) {
    if (timeoutAddress == 0) {
        return std::nullopt;
    }
    const std::uint64_t low = memory().read32(timeoutAddress);
    const std::uint64_t high = memory().read32(timeoutAddress + 4);
    std::int64_t units = static_cast<std::int64_t>((high << 32) | low);
    if (units > 0) {
        // An absolute system time: turn it into "this long from now".
        units = static_cast<std::int64_t>(systemTime()) - units;
        if (units > 0) {
            units = 0; // Already in the past.
        }
    }
    const auto duration = std::chrono::nanoseconds(-units * 100);
    return std::chrono::steady_clock::now() + duration;
}

std::uint32_t waitForObjects(std::span<const std::uint32_t> objects, std::uint32_t waitType,
                             const Deadline& deadline) {
    std::uint32_t satisfiedIndex = 0;
    const auto ready = [&] {
        if (waitType == kWaitAll) {
            for (const std::uint32_t object : objects) {
                if (!isSignalled(object)) {
                    return false;
                }
            }

            return true;
        }

        for (std::uint32_t i = 0; i < objects.size(); ++i) {
            if (isSignalled(objects[i])) {
                satisfiedIndex = i;
                return true;
            }
        }

        return false;
    };

    if (!waitUntil(ready, deadline)) {
        return status::kTimeout;
    }
    if (waitType == kWaitAll) {
        for (const std::uint32_t object : objects) {
            consumeSignal(object);
        }
        return kStatusWait0;
    }
    consumeSignal(objects[satisfiedIndex]);
    return kStatusWait0 + satisfiedIndex;
}

} // namespace retricky::kernel
