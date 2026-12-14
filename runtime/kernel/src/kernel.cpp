#include "retricky/kernel/kernel.h"

#include "retricky/core/log.h"
#include "retricky/kernel/guest_layout.h"
#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/kernel_exports.h"

#include <array>
#include <string>
#include <utility>

namespace retricky::kernel {

namespace {

// Kernel ordinals run from 1 to about 370 on every kernel version.
constexpr std::uint32_t kOrdinalLimit = 400;

struct KernelState {
    core::GuestMemory* memory = nullptr;
    std::array<std::uint32_t, kOrdinalLimit> variableAddresses{};
};

KernelState g_kernel;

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
    g_kernel.memory->write32(address, variable.variableInitialValue);
    g_kernel.variableAddresses[variable.ordinal] = address;
}

std::string describeArguments(const KernelCall& call) {
    std::string text = "(";
    for (std::uint32_t i = 0; i < call.function().argumentCount; ++i) {
        text += (i == 0 ? "" : ", ") + core::hex32(call.argument(i));
    }
    return text + ")";
}

} // namespace

void installKernel(core::GuestMemory& memory, const xbe::XbeFile& xbe) {
    g_kernel = KernelState{};
    g_kernel.memory = &memory;

    memory.commit(kKernelDataAddress, kKernelDataSize);
    std::uint32_t nextVariable = kKernelDataAddress + kProcessorControlBlockSize;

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
            memory.write32(tableEntry, g_kernel.variableAddresses[ordinal]);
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
    return g_kernel.memory;
}

std::uint32_t kernelVariableAddress(std::uint32_t ordinal) {
    return ordinal < kOrdinalLimit ? g_kernel.variableAddresses[ordinal] : 0;
}

void callKernelFunction(std::uint32_t ordinal) {
    const KernelExport* function = findKernelExport(ordinal);
    if (function == nullptr || g_kernel.memory == nullptr) {
        core::fatalError("kernel",
                         "Call to unknown kernel function number " + std::to_string(ordinal));
    }

    RetrickyRegisters registers;
    retricky_read_registers(&registers);
    KernelCall call(*function, *g_kernel.memory, registers.esp, registers.ecx, registers.edx);

    if (function->implementation == nullptr) {
        core::fatalError("kernel", "The game called " + std::string(function->name) +
                                       describeArguments(call) + " (kernel function " +
                                       std::to_string(ordinal) + ") from " +
                                       core::hex32(call.returnAddress()) +
                                       ". ReTricky does not implement it yet.");
    }

    core::logDebug("kernel", std::string(function->name) + describeArguments(call));
    std::uint64_t result = 0;
    try {
        result = function->implementation(call);
    } catch (const std::exception& error) {
        // Exceptions must not travel back into the translated code, which is C.
        core::fatalError("kernel", std::string(function->name) + " failed: " + error.what());
    }

    // Read the registers again: the implementation may have changed them, for
    // example when it ran game code (a callback) before returning.
    retricky_read_registers(&registers);
    registers.eax = static_cast<std::uint32_t>(result);
    registers.edx = static_cast<std::uint32_t>(result >> 32);
    registers.esp += call.bytesToPop();
    retricky_write_registers(&registers);
}

} // namespace retricky::kernel
