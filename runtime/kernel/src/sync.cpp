// Kernel functions for handles, events, waiting and critical sections.

#include "files.h"
#include "guest_cpu.h"
#include "kernel_context.h"
#include "kernel_functions.h"
#include "objects.h"
#include "threads.h"

#include "retricky/core/log.h"

#include <cstdint>
#include <deque>
#include <map>
#include <vector>

namespace retricky::kernel {

namespace {

// The handle value that means "the calling thread".
constexpr std::uint32_t kCurrentThreadHandle = 0xFFFFFFFE;

// Layout of a critical section (RTL_CRITICAL_SECTION) after its dispatcher header.
constexpr std::uint32_t kLockCountOffset = 0x10;
constexpr std::uint32_t kRecursionCountOffset = 0x14;
constexpr std::uint32_t kOwningThreadOffset = 0x18;

std::uint32_t objectFor(std::uint32_t handle) {
    if (handle == kCurrentThreadHandle) {
        return currentThreadObject();
    }
    return objectForHandle(handle);
}

// Collects the objects behind a guest array of handles or object pointers.
std::vector<std::uint32_t> readObjectList(std::uint32_t count, std::uint32_t array,
                                          bool arrayHoldsHandles) {
    std::vector<std::uint32_t> objects;
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t entry = memory().read32(array + 4 * i);
        objects.push_back(arrayHoldsHandles ? objectFor(entry) : entry);
    }
    return objects;
}

std::uint32_t waitForHandles(std::vector<std::uint32_t> objects, std::uint32_t waitType,
                             std::uint32_t timeoutAddress) {
    for (const std::uint32_t object : objects) {
        if (object == 0) {
            return status::kInvalidHandle;
        }
    }
    return waitForObjects(objects, waitType, deadlineFromTimeout(timeoutAddress));
}

} // namespace

// ---- Handles and objects ----

std::uint64_t NtClose(KernelCall& call) {
    const std::uint32_t object = objectForHandle(call.argument(0));
    if (!closeHandle(call.argument(0))) {
        return status::kInvalidHandle;
    }
    releaseFileObject(object); // Each file has one handle, so this was its last.
    return status::kSuccess;
}

std::uint64_t ObReferenceObjectByHandle(KernelCall& call) {
    const std::uint32_t object = objectFor(call.argument(0));
    const std::uint32_t objectOut = call.argument(2);
    if (object == 0) {
        return status::kInvalidHandle;
    }
    memory().write32(objectOut, object);
    return status::kSuccess;
}

std::uint64_t ObfDereferenceObject(KernelCall&) {
    // Objects are never freed, so there is no reference count to lower.
    return 0;
}

// ---- Events ----

std::uint64_t NtCreateEvent(KernelCall& call) {
    const std::uint32_t handleOut = call.argument(0);
    const std::uint32_t eventType = call.argument(2);
    const std::uint32_t initialState = call.argument(3);

    const std::uint32_t event = allocateKernelObject(kDispatcherHeaderSize);
    memory().write8(event, static_cast<std::uint8_t>(eventType));
    memory().write8(event + 2, kDispatcherHeaderSize / 4);
    memory().write32(event + kSignalStateOffset, initialState != 0 ? 1 : 0);
    memory().write32(handleOut, createHandle(event));
    return status::kSuccess;
}

std::uint64_t NtSetEvent(KernelCall& call) {
    const std::uint32_t event = objectForHandle(call.argument(0));
    const std::uint32_t previousStateOut = call.argument(1);
    if (event == 0) {
        return status::kInvalidHandle;
    }
    if (previousStateOut != 0) {
        memory().write32(previousStateOut, static_cast<std::uint32_t>(signalState(event)));
    }
    setSignalState(event, 1);
    return status::kSuccess;
}

std::uint64_t NtClearEvent(KernelCall& call) {
    const std::uint32_t event = objectForHandle(call.argument(0));
    if (event == 0) {
        return status::kInvalidHandle;
    }
    memory().write32(event + kSignalStateOffset, 0);
    return status::kSuccess;
}

std::uint64_t KeSetEvent(KernelCall& call) {
    const std::uint32_t event = call.argument(0);
    const std::int32_t previous = signalState(event);
    setSignalState(event, 1);
    return static_cast<std::uint32_t>(previous);
}

// ---- Waiting ----

std::uint64_t NtWaitForSingleObject(KernelCall& call) {
    // (handle, alertable, timeout)
    return waitForHandles({objectFor(call.argument(0))}, kWaitAny, call.argument(2));
}

std::uint64_t NtWaitForSingleObjectEx(KernelCall& call) {
    // (handle, wait mode, alertable, timeout)
    return waitForHandles({objectFor(call.argument(0))}, kWaitAny, call.argument(3));
}

std::uint64_t NtWaitForMultipleObjectsEx(KernelCall& call) {
    // (count, handles, wait type, wait mode, alertable, timeout)
    return waitForHandles(readObjectList(call.argument(0), call.argument(1), true),
                          call.argument(2), call.argument(5));
}

std::uint64_t KeWaitForSingleObject(KernelCall& call) {
    // (object, wait reason, wait mode, alertable, timeout)
    const std::uint32_t object = call.argument(0);
    return waitForObjects({&object, 1}, kWaitAny, deadlineFromTimeout(call.argument(4)));
}

std::uint64_t KeWaitForMultipleObjects(KernelCall& call) {
    // (count, objects, wait type, wait reason, wait mode, alertable, timeout, wait blocks)
    const std::vector<std::uint32_t> objects =
        readObjectList(call.argument(0), call.argument(1), false);
    return waitForObjects(objects, call.argument(2), deadlineFromTimeout(call.argument(6)));
}

// ---- Critical sections ----

std::uint64_t RtlInitializeCriticalSection(KernelCall& call) {
    const std::uint32_t section = call.argument(0);
    memory().fill(section, 0x1C, 0);
    memory().write8(section, object_type::kSynchronizationEvent);
    memory().write8(section + 2, kDispatcherHeaderSize / 4);
    memory().write32(section + kLockCountOffset, 0xFFFFFFFF); // -1: nobody holds or waits
    return 0;
}

// Threads waiting for each critical section, first come first served. Only
// used while holding the guest CPU, like the sections themselves.
namespace {
std::map<std::uint32_t, std::deque<std::uint32_t>> g_sectionWaiters;
} // namespace

std::uint64_t RtlEnterCriticalSection(KernelCall& call) {
    const std::uint32_t section = call.argument(0);
    const std::uint32_t self = currentThreadObject();
    memory().write32(section + kLockCountOffset, memory().read32(section + kLockCountOffset) + 1);

    const std::uint32_t owner = memory().read32(section + kOwningThreadOffset);
    if (owner == 0) {
        memory().write32(section + kOwningThreadOffset, self);
    } else if (owner != self) {
        // Queue up: RtlLeaveCriticalSection hands the section to the first
        // waiting thread. Without the hand-over, a thread that leaves and
        // enters again in a loop takes the section back before a waiting
        // thread gets to run, and the waiting thread can wait forever. (On the
        // Xbox the woken thread runs at once, with a priority boost.)
        g_sectionWaiters[section].push_back(self);
        waitUntil([&] { return memory().read32(section + kOwningThreadOffset) == self; },
                  std::nullopt);
    }
    memory().write32(section + kRecursionCountOffset,
                     memory().read32(section + kRecursionCountOffset) + 1);
    return 0;
}

std::uint64_t RtlLeaveCriticalSection(KernelCall& call) {
    const std::uint32_t section = call.argument(0);
    const std::uint32_t recursion = memory().read32(section + kRecursionCountOffset) - 1;
    memory().write32(section + kRecursionCountOffset, recursion);
    memory().write32(section + kLockCountOffset, memory().read32(section + kLockCountOffset) - 1);
    if (recursion != 0) {
        return 0;
    }

    // Hand the section to the thread that has waited longest, if any.
    std::uint32_t nextOwner = 0;
    const auto waiters = g_sectionWaiters.find(section);
    if (waiters != g_sectionWaiters.end()) {
        nextOwner = waiters->second.front();
        waiters->second.pop_front();
        if (waiters->second.empty()) {
            g_sectionWaiters.erase(waiters);
        }
    }
    memory().write32(section + kOwningThreadOffset, nextOwner);
    if (nextOwner != 0) {
        notifyWaiters();
    }
    return 0;
}

} // namespace retricky::kernel
