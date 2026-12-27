#include "retricky/kernel/lifted_code_hooks.h"

#include "guest_cpu.h"
#include "thread_report.h"
#include "threads.h"

#include "retricky/core/log.h"
#include "retricky/kernel/kernel.h"

#include <mutex>
#include <set>
#include <span>
#include <string>

namespace retricky::kernel {

namespace {

// Debug-service number for "print this text".
constexpr std::uint32_t kDebugPrintService = 1;

// Warns once per hardware port, so a port read in a loop does not flood the log.
void warnOncePerPort(std::uint32_t port, const char* direction) {
    static std::mutex mutex;
    static std::set<std::uint32_t> reported;
    std::lock_guard lock(mutex);
    if (reported.insert(port).second) {
        core::logWarning("hardware", std::string("The game ") + direction + " hardware port " +
                                         core::hex32(port) +
                                         ", which is not emulated. Reads return 0.");
    }
}

} // namespace

} // namespace retricky::kernel

using namespace retricky;

extern "C" RetrickyGuestFunction retricky_lookup_kernel_function(uint32_t address) {
    return kernel::lookupKernelFunction(address);
}

extern "C" void retricky_report_bad_call(uint32_t address, int is_code) {
    if (is_code) {
        core::fatalError("cpu", "The game called " + core::hex32(address) +
                                    ", where there is no translated code. The lifter did not "
                                    "find a function starting there.");
    }
    core::fatalError("cpu", "The game called " + core::hex32(address) +
                                ", which is not code (for example a null function pointer). "
                                "This usually means something the game relies on is not "
                                "emulated correctly yet.");
}

extern "C" void retricky_guest_cpu_preempt(uint32_t address) {
    kernel::thread_report::inLoop(address);
    if (kernel::currentThreadMayBePreempted()) {
        kernel::guest_cpu::yieldIfTimeSliceOver();
    }
}

extern "C" uint32_t retricky_port_in(uint32_t port, int width) {
    (void)width;
    kernel::warnOncePerPort(port, "read");
    return 0;
}

extern "C" void retricky_port_out(uint32_t port, uint32_t value, int width) {
    (void)value;
    (void)width;
    kernel::warnOncePerPort(port, "wrote to");
}

extern "C" void retricky_debug_service(uint32_t service, uint32_t argument) {
    core::GuestMemory* memory = kernel::installedMemory();
    if (service != kernel::kDebugPrintService || memory == nullptr) {
        core::logDebug("game", "Debug service " + std::to_string(service) + " called");
        return;
    }

    // The argument points to an ANSI_STRING: 16-bit length, 16-bit capacity,
    // then the address of the characters.
    try {
        const std::uint16_t length = memory->read16(argument);
        const std::uint32_t characters = memory->read32(argument + 4);
        std::string text(length, '\0');
        memory->readBytes(characters, std::as_writable_bytes(std::span(text.data(), text.size())));

        while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
            text.pop_back();
        }

        core::logInfo("game", text);
    } catch (const core::GuestMemoryError&) {
        core::logWarning("game",
                         "Debug print with an unreadable string at " + core::hex32(argument));
    }
}
