#include "retricky/kernel/kernel.h"

#include "kernel_context.h"
#include "thread_report.h"

#include "retricky/core/log.h"
#include "retricky/kernel/guest_layout.h"
#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/kernel_exports.h"

#include <algorithm>
#include <array>
#include <string>
#include <utility>

namespace retricky::kernel {

namespace {

// Kernel ordinals run from 1 to about 370 on every kernel version.
constexpr std::uint32_t kOrdinalLimit = 400;

KernelContext g_context;
std::array<std::uint32_t, kOrdinalLimit> g_variableAddresses{};

// One small stand-in function per ordinal. The translated code calls kernel
// functions through plain function pointers that carry no arguments, so each
// ordinal needs its own function to know which kernel function was meant.
template <std::uint32_t Ordinal> void kernelFunctionStandIn() {
    callKernelFunction(Ordinal);
}

template <std::uint32_t... Ordinals>
constexpr std::array<GuestFunction, sizeof...(Ordinals)>
makeStandIns(std::integer_sequence<std::uint32_t, Ordinals...>) {
    return {&kernelFunctionStandIn<Ordinals>...};
}

constexpr auto kStandIns = makeStandIns(std::make_integer_sequence<std::uint32_t, kOrdinalLimit>());

// Places each imported kernel variable in the kernel data area.
void placeVariable(const KernelExport& variable, std::uint32_t& nextAddress) {
    const std::uint32_t address = nextAddress;
    nextAddress += (variable.variableSize + 15) & ~15u; // Keep each one 16-byte aligned.
    if (nextAddress > kKernelDataAddress + kKernelDataSize) {
        throw KernelSetupError("The kernel data area is full");
    }
    g_context.memory->write32(address, variable.variableInitialValue);
    g_variableAddresses[variable.ordinal] = address;
}

std::string describeArguments(const KernelCall& call) {
    std::string text = "(";
    for (std::uint32_t i = 0; i < call.function().argumentCount; ++i) {
        text += (i == 0 ? "" : ", ") + core::hex32(call.argument(i));
    }
    return text + ")";
}

// Reads the XBE's thread-local storage directory: template start and end,
// address of the TLS index variable, callbacks, size of zero fill. The game's
// libraries set the index variable themselves.
void readThreadLocalStorage(core::GuestMemory& memory, const xbe::XbeFile& xbe) {
    const std::uint32_t directory = xbe.tlsDirectoryAddress();
    if (directory == 0) {
        return;
    }
    ThreadLocalStorage& tls = g_context.threadLocalStorage;
    tls.templateStart = memory.read32(directory + 0);
    tls.templateEnd = memory.read32(directory + 4);
    tls.zeroFillSize = memory.read32(directory + 16);
}

// Keeps the game's own image out of the memory handed out to the game.
void claimImage(const xbe::XbeFile& xbe) {
    std::uint32_t imageEnd = xbe.baseAddress() + std::max(xbe.imageSize(), xbe.headerSize());
    for (const xbe::Section& section : xbe.sections()) {
        imageEnd = std::max(imageEnd, section.virtualAddress + section.virtualSize);
    }
    const std::uint32_t reserved = ((imageEnd + 0xFFFF) & ~0xFFFFu) - xbe.baseAddress();
    g_context.virtualMemory.claim(xbe.baseAddress(), reserved);
}

} // namespace

KernelContext& context() {
    return g_context;
}

void installKernel(core::GuestMemory& memory, const xbe::XbeFile& xbe) {
    g_context = KernelContext{};
    g_context.memory = &memory;
    g_variableAddresses = {};
    claimImage(xbe);
    readThreadLocalStorage(memory, xbe);

    memory.commit(kKernelDataAddress, kKernelDataSize);
    std::uint32_t nextVariable = kKernelDataAddress;

    std::uint32_t tableEntry = xbe.kernelImportTableAddress();
    for (const std::uint32_t ordinal : xbe.kernelImports()) {
        const KernelExport* entry = findKernelExport(ordinal);
        if (entry == nullptr || ordinal >= kOrdinalLimit) {
            throw KernelSetupError("The game imports kernel export number " +
                                   std::to_string(ordinal) +
                                   ", which ReTricky does not know. This XBE is not the "
                                   "supported SSX Tricky release.");
        }

        if (entry->kind == ExportKind::Variable) {
            placeVariable(*entry, nextVariable);
            memory.write32(tableEntry, g_variableAddresses[ordinal]);
        } else {
            memory.write32(tableEntry, kKernelFunctionBase + ordinal);
        }

        tableEntry += 4;
    }

    core::logInfo("kernel",
                  "Connected " + std::to_string(xbe.kernelImports().size()) + " kernel imports");
}

GuestFunction lookupKernelFunction(std::uint32_t address) {
    if (address < kKernelFunctionBase || address - kKernelFunctionBase >= kOrdinalLimit) {
        return nullptr;
    }
    const std::uint32_t ordinal = address - kKernelFunctionBase;
    const KernelExport* entry = findKernelExport(ordinal);
    if (entry == nullptr || entry->kind != ExportKind::Function) {
        return nullptr;
    }
    return kStandIns[ordinal];
}

core::GuestMemory* installedMemory() {
    return g_context.memory;
}

std::uint32_t kernelVariableAddress(std::uint32_t ordinal) {
    return ordinal < kOrdinalLimit ? g_variableAddresses[ordinal] : 0;
}

void callKernelFunction(std::uint32_t ordinal) {
    const KernelExport* function = findKernelExport(ordinal);
    if (function == nullptr || g_context.memory == nullptr) {
        core::fatalError("kernel",
                         "Call to unknown kernel function number " + std::to_string(ordinal));
    }

    RetrickyRegisters registers;
    retricky_read_registers(&registers);
    KernelCall call(*function, *g_context.memory, registers.esp, registers.ecx, registers.edx);

    if (function->implementation == nullptr) {
        core::fatalError("kernel", "The game called " + std::string(function->name) +
                                       describeArguments(call) + " (kernel function " +
                                       std::to_string(ordinal) + ") from " +
                                       core::hex32(call.returnAddress()) +
                                       ". ReTricky does not implement it yet.");
    }

    if (core::isLogged(core::LogLevel::Debug)) { // The game calls the kernel very often.
        core::logDebug("kernel", std::string(function->name) + describeArguments(call));
    }
    std::uint64_t result = 0;
    thread_report::enteringKernelFunction(*function);
    try {
        result = function->implementation(call);
    } catch (const std::exception& error) {
        // Exceptions must not travel back into the translated code, which is C.
        core::fatalError("kernel", std::string(function->name) + " failed: " + error.what());
    }

    thread_report::leftKernelFunction();

    // Read the registers again: the implementation may have changed them, for
    // example when it ran game code (a callback) before returning.
    retricky_read_registers(&registers);
    registers.eax = static_cast<std::uint32_t>(result);
    registers.edx = static_cast<std::uint32_t>(result >> 32);
    registers.esp += call.bytesToPop();
    retricky_write_registers(&registers);
}

} // namespace retricky::kernel
