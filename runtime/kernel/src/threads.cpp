#include "threads.h"

#include "retricky/kernel/kernel.h"

#include "guest_cpu.h"
#include "host_thread.h"
#include "kernel_context.h"
#include "kernel_functions.h"
#include "objects.h"
#include "thread_report.h"
#include "time_keeping.h"

#include "retricky/core/log.h"
#include "retricky/kernel/guest_registers.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>
#include <thread>

namespace retricky::kernel {

namespace {

// Guest stacks are reserved in 64 KiB steps, like other virtual memory.
constexpr std::uint32_t kStackGranularity = 0x10000;
constexpr std::uint32_t kMinimumStackSize = 0x40000;

// What the runtime keeps about each game thread, besides its guest-side objects.
struct ThreadRecord {
    std::uint32_t id = 0;
    std::uint32_t pcr = 0;
    std::uint32_t suspendCount = 0;
    std::int32_t priority = 0;
};

// Keyed by thread object address. Only touched while holding the guest CPU.
std::map<std::uint32_t, ThreadRecord> g_threads;
std::uint32_t g_nextThreadId = 1;

thread_local std::uint32_t t_currentThread = 0;
thread_local std::uint32_t t_currentPcr = 0;

// Counts running game threads, so runGame() can wait for the last one.
std::mutex g_liveMutex;
std::condition_variable g_liveChanged;
int g_liveThreads = 0;

// Everything a new thread needs in guest memory.
struct NewThread {
    std::uint32_t threadObject = 0;
    std::uint32_t pcr = 0;
    std::uint32_t stackPointer = 0;
};

// The size of the thread-local storage area the Xbox kernel puts at the top of
// the game's first thread's stack: the TLS block (template plus zero fill),
// rounded up to 16 bytes, plus a 4-byte pointer to it. The game's libraries
// use the same formula for the threads they create.
std::uint32_t firstThreadTlsSize() {
    const ThreadLocalStorage& tls = context().threadLocalStorage;
    const std::uint32_t blockSize = tls.templateEnd - tls.templateStart + tls.zeroFillSize;
    return ((blockSize + 15) & ~15u) + 4;
}

// Sets up the stack, thread-local storage, thread object and processor
// control block for a new thread.
//
// Thread-local storage sits at the very top of the stack, just below
// StackBase (fs:[4]): first a pointer to the TLS block, then the block itself.
// The game finds the pointer at StackBase + 4 * (TLS index), with a negative
// index its libraries set up, so the layout must match the console's exactly.
NewThread createThreadObjects(std::uint32_t requestedStackSize, std::uint32_t tlsSize) {
    KernelContext& kernel = context();
    const std::uint32_t stackSize = std::max(
        kMinimumStackSize, (requestedStackSize + kStackGranularity - 1) & ~(kStackGranularity - 1));
    const auto stackBottom = kernel.virtualMemory.allocate(stackSize, kStackGranularity);
    if (!stackBottom) {
        core::fatalError("threads", "Out of memory for a thread stack");
    }
    memory().commit(*stackBottom, stackSize);

    const std::uint32_t stackBase = *stackBottom + stackSize;
    const std::uint32_t tlsData = stackBase - ((tlsSize + 3) & ~3u);
    if (tlsSize >= 4) {
        // The kernel fills it in the way the game's own thread start-up code
        // does, so the first thread (which the kernel starts) is ready too.
        const std::uint32_t tlsBlock = tlsData + 4;
        memory().write32(tlsData, tlsBlock);
        const ThreadLocalStorage& tls = kernel.threadLocalStorage;
        const std::uint32_t templateSize =
            std::min(tls.templateEnd - tls.templateStart, tlsSize - 4);
        for (std::uint32_t i = 0; i < templateSize; ++i) {
            memory().write8(tlsBlock + i, memory().read8(tls.templateStart + i));
        }
        // The zero-fill part is already zero: new memory starts that way.
    }

    NewThread thread;
    thread.threadObject = allocateKernelObject(kThreadObjectSize);
    memory().write8(thread.threadObject, object_type::kThread);
    memory().write8(thread.threadObject + 2, kThreadObjectSize / 4);
    memory().write32(thread.threadObject + kThreadTlsDataOffset, tlsSize >= 4 ? tlsData : 0);

    thread.pcr = allocateKernelObject(kPcrSize);
    memory().write32(thread.pcr + kPcrExceptionListOffset, 0xFFFFFFFF); // No exception handlers yet
    memory().write32(thread.pcr + kPcrStackBaseOffset, stackBase);
    memory().write32(thread.pcr + kPcrStackLimitOffset, *stackBottom);
    memory().write32(thread.pcr + kPcrSelfOffset, thread.pcr);
    memory().write32(thread.pcr + kPcrPrcbOffset, thread.pcr + kPcrCurrentThreadOffset);
    memory().write32(thread.pcr + kPcrCurrentThreadOffset, thread.threadObject);

    thread.stackPointer = tlsData; // The stack grows down from below the TLS area.
    return thread;
}

// Pushes a 32-bit value onto a guest stack.
void push(std::uint32_t& stackPointer, std::uint32_t value) {
    stackPointer -= 4;
    memory().write32(stackPointer, value);
}

// The body of every game thread's host thread.
void runThread(NewThread thread, std::uint32_t routine) {
    guest_cpu::Hold cpu;
    t_currentThread = thread.threadObject;
    t_currentPcr = thread.pcr;
    thread_report::threadStarted(g_threads[thread.threadObject].id);

    // A thread created suspended waits here until NtResumeThread.
    waitUntil([&] { return g_threads[thread.threadObject].suspendCount == 0; }, std::nullopt);

    if (!retricky_run_guest_thread(routine, thread.stackPointer, thread.pcr)) {
        core::fatalError("threads", "A thread was started at " + core::hex32(routine) +
                                        ", where there is no translated code");
    }

    // The thread has ended, by returning or through PsTerminateSystemThread.
    setSignalState(thread.threadObject, 1); // Wakes threads waiting for it to end.
    thread_report::threadEnded();
    g_threads.erase(thread.threadObject);
    {
        std::lock_guard lock(g_liveMutex);
        --g_liveThreads;
    }
    g_liveChanged.notify_all();
}

std::uint32_t startThread(std::uint32_t routine, std::uint32_t stackSize, std::uint32_t tlsSize,
                          std::initializer_list<std::uint32_t> arguments, bool suspended) {
    NewThread thread = createThreadObjects(stackSize, tlsSize);
    // Arguments are pushed last first, then a return address of 0: the thread
    // ends when its routine returns.
    for (auto argument = std::rbegin(arguments); argument != std::rend(arguments); ++argument) {
        push(thread.stackPointer, *argument);
    }
    push(thread.stackPointer, 0);

    ThreadRecord& record = g_threads[thread.threadObject];
    record.id = g_nextThreadId++;
    record.pcr = thread.pcr;
    record.suspendCount = suspended ? 1 : 0;
    memory().write32(thread.threadObject + kThreadUniqueIdOffset, record.id);

    {
        std::lock_guard lock(g_liveMutex);
        ++g_liveThreads;
    }
    if (!startHostThread([thread, routine] { runThread(thread, routine); })) {
        core::fatalError("threads", "The host refused to create a thread");
    }
    core::logInfo("threads",
                  "Started thread " + std::to_string(record.id) + " at " + core::hex32(routine));
    return thread.threadObject;
}

} // namespace

void startServiceThread(const char* name, std::function<void()> body) {
    // Service threads run game callbacks (DPCs), which may use TLS too.
    NewThread thread = createThreadObjects(0, firstThreadTlsSize());
    if (!startHostThread([thread, body = std::move(body)] {
            t_currentThread = thread.threadObject;
            t_currentPcr = thread.pcr;
            retricky_set_thread_context(thread.stackPointer, thread.pcr);
            body();
        })) {
        core::fatalError("threads", "The host refused to create a thread");
    }
    core::logDebug("threads", std::string("Started service thread: ") + name);
}

void runGame(std::uint32_t entryPoint) {
    constexpr std::uint32_t kKeTickCountOrdinal = 156;
    startTickThread(kernelVariableAddress(kKeTickCountOrdinal));
    thread_report::start();
    {
        guest_cpu::Hold cpu;
        startThread(entryPoint, 0, firstThreadTlsSize(), {}, false);
    }
    std::unique_lock lock(g_liveMutex);
    g_liveChanged.wait(lock, [] { return g_liveThreads == 0; });
}

std::uint32_t currentThreadObject() {
    return t_currentThread;
}

std::uint32_t currentPcr() {
    return t_currentPcr;
}

bool currentThreadMayBePreempted() {
    return t_currentPcr == 0 || memory().read8(t_currentPcr + kPcrIrqlOffset) < kDispatchLevel;
}

// ---- Kernel functions ----

std::uint64_t PsCreateSystemThreadEx(KernelCall& call) {
    const std::uint32_t handleOut = call.argument(0);
    const std::uint32_t kernelStackSize = call.argument(2);
    const std::uint32_t tlsSize = call.argument(3);
    const std::uint32_t threadIdOut = call.argument(4);
    const std::uint32_t startContext1 = call.argument(5);
    const std::uint32_t startContext2 = call.argument(6);
    const bool createSuspended = call.argument(7) != 0;
    const std::uint32_t systemRoutine = call.argument(9);

    // The new thread runs systemRoutine(startContext1, startContext2). For game
    // threads, systemRoutine is the Xbox libraries' thread start-up code and the
    // contexts are the game's thread function and its parameter.
    const std::uint32_t thread = startThread(systemRoutine, kernelStackSize, tlsSize,
                                             {startContext1, startContext2}, createSuspended);
    if (handleOut != 0) {
        memory().write32(handleOut, createHandle(thread));
    }
    if (threadIdOut != 0) {
        memory().write32(threadIdOut, g_threads[thread].id);
    }
    return status::kSuccess;
}

std::uint64_t PsTerminateSystemThread(KernelCall&) {
    retricky_exit_guest_thread(); // Continues at the end of runThread().
    return status::kSuccess;
}

std::uint64_t NtResumeThread(KernelCall& call) {
    const std::uint32_t thread = objectForHandle(call.argument(0));
    const std::uint32_t previousCountOut = call.argument(1);
    const auto found = g_threads.find(thread);
    if (found == g_threads.end()) {
        return status::kInvalidHandle;
    }
    if (previousCountOut != 0) {
        memory().write32(previousCountOut, found->second.suspendCount);
    }
    if (found->second.suspendCount > 0) {
        --found->second.suspendCount;
        notifyWaiters();
    }
    return status::kSuccess;
}

std::uint64_t KeSetBasePriorityThread(KernelCall& call) {
    // Priorities are recorded but not used: every game thread gets equal turns.
    const auto found = g_threads.find(call.argument(0));
    if (found == g_threads.end()) {
        return 0;
    }
    const std::int32_t previous = found->second.priority;
    found->second.priority = static_cast<std::int32_t>(call.argument(1));
    if (found->second.priority != previous) {
        // Logged to see which threads the game wants to run first.
        core::logInfo("threads", "Thread " + std::to_string(found->second.id) +
                                     " priority set to " + std::to_string(found->second.priority));
    }
    return static_cast<std::uint32_t>(previous);
}

std::uint64_t KeDelayExecutionThread(KernelCall& call) {
    const Deadline deadline = deadlineFromTimeout(call.argument(2));
    guest_cpu::Release giveUpCpu;
    if (deadline) {
        std::this_thread::sleep_until(*deadline);
    }
    std::this_thread::yield();
    return status::kSuccess;
}

std::uint64_t KeRaiseIrqlToDpcLevel(KernelCall&) {
    const std::uint8_t previous = memory().read8(t_currentPcr + kPcrIrqlOffset);
    memory().write8(t_currentPcr + kPcrIrqlOffset, kDispatchLevel);
    return previous;
}

std::uint64_t KfRaiseIrql(KernelCall& call) {
    const std::uint8_t previous = memory().read8(t_currentPcr + kPcrIrqlOffset);
    memory().write8(t_currentPcr + kPcrIrqlOffset, static_cast<std::uint8_t>(call.argument(0)));
    return previous;
}

std::uint64_t KfLowerIrql(KernelCall& call) {
    memory().write8(t_currentPcr + kPcrIrqlOffset, static_cast<std::uint8_t>(call.argument(0)));
    return 0;
}

} // namespace retricky::kernel
