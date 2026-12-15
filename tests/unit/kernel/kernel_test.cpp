#include "retricky/kernel/guest_layout.h"
#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/kernel.h"
#include "retricky/kernel/kernel_exports.h"
#include "retricky/kernel/xbe_loader.h"

#include "simple_test.h"
#include "test_xbe_builder.h"

using namespace retricky;
using namespace retricky::kernel;

// The kernel reads the game's registers through these. Here they are plain
// variables the tests can set.
namespace {
RetrickyRegisters g_testRegisters{};
}
extern "C" void retricky_read_registers(RetrickyRegisters* registers) {
    *registers = g_testRegisters;
}
extern "C" void retricky_write_registers(const RetrickyRegisters* registers) {
    g_testRegisters = *registers;
}
// These tests run no game code.
extern "C" int retricky_run_guest_thread(uint32_t, uint32_t, uint32_t) {
    return 0;
}
extern "C" void retricky_exit_guest_thread(void) {}
extern "C" void retricky_set_preempt_request(int) {}
extern "C" uint32_t retricky_call_guest_function(uint32_t, const uint32_t*, int) {
    return 0;
}
extern "C" void retricky_set_thread_context(uint32_t, uint32_t) {}

void exportTableIsSortedAndComplete() {
    const auto exports = kernelExports();
    CHECK_EQUAL(exports.size(), std::size_t(114)); // SSX Tricky imports 114.
    for (std::size_t i = 1; i < exports.size(); ++i) {
        CHECK(exports[i - 1].ordinal < exports[i].ordinal);
    }
    CHECK(findKernelExport(187) != nullptr);
    CHECK(findKernelExport(187)->name == "NtClose");
    CHECK(findKernelExport(156)->kind == ExportKind::Variable);
    CHECK(findKernelExport(5) == nullptr); // DbgBreakPoint: not imported by the game.
}

void loaderCopiesHeadersAndSections() {
    core::GuestMemory memory;
    const xbe::XbeFile xbe(test_xbe::build());
    const LoadedImage image = loadXbe(xbe, memory);

    CHECK_EQUAL(image.entryPoint, test_xbe::kEntryPoint);
    CHECK_EQUAL(image.codeStart, test_xbe::kTextAddress);
    CHECK_EQUAL(image.codeEnd, test_xbe::kTextAddress + 0x1000);
    CHECK_EQUAL(memory.read32(test_xbe::kBase), 0x48454258u); // "XBEH"
    // The builder puts the kernel import table at the start of .rdata.
    CHECK_EQUAL(memory.read32(test_xbe::kDataAddress), 0x80000000u | 1u);
}

void installFillsImportTable() {
    core::GuestMemory memory;
    test_xbe::Options options;
    options.kernelImports = {1, 156, 187}; // A function, a variable, a function.
    const xbe::XbeFile xbe(test_xbe::build(options));
    loadXbe(xbe, memory);
    installKernel(memory, xbe);

    CHECK_EQUAL(memory.read32(test_xbe::kDataAddress), kKernelFunctionBase + 1);
    CHECK_EQUAL(memory.read32(test_xbe::kDataAddress + 8), kKernelFunctionBase + 187);

    const std::uint32_t tickCount = memory.read32(test_xbe::kDataAddress + 4);
    CHECK_EQUAL(tickCount, kernelVariableAddress(156));
    CHECK(tickCount >= kKernelDataAddress && tickCount < kKernelDataAddress + kKernelDataSize);
    CHECK(memory.isCommitted(tickCount));

    CHECK(lookupKernelFunction(kKernelFunctionBase + 187) != nullptr);
    CHECK(lookupKernelFunction(kKernelFunctionBase + 156) == nullptr); // A variable.
    CHECK(lookupKernelFunction(0x00011000) == nullptr);
}

void installRejectsUnknownImports() {
    core::GuestMemory memory;
    test_xbe::Options options;
    options.kernelImports = {1, 5};
    const xbe::XbeFile xbe(test_xbe::build(options));
    loadXbe(xbe, memory);
    bool threw = false;
    try {
        installKernel(memory, xbe);
    } catch (const KernelSetupError&) {
        threw = true;
    }
    CHECK(threw);
}

void readsStdcallArguments() {
    core::GuestMemory memory;
    memory.commit(0x1000, 0x1000);
    memory.write32(0x1800, 0x12345); // Return address
    memory.write32(0x1804, 10);
    memory.write32(0x1808, 20);
    memory.write32(0x180C, 30);

    const KernelCall call(*findKernelExport(99), memory, 0x1800, 0,
                          0); // KeDelayExecutionThread, 3 args
    CHECK_EQUAL(call.returnAddress(), 0x12345u);
    CHECK_EQUAL(call.argument(0), 10u);
    CHECK_EQUAL(call.argument(2), 30u);
    CHECK_EQUAL(call.bytesToPop(), 16u);
}

void readsFastcallArguments() {
    core::GuestMemory memory;
    memory.commit(0x1000, 0x1000);
    const KernelCall call(*findKernelExport(87), memory, 0x1800, 111, 222); // IofCompleteRequest
    CHECK_EQUAL(call.argument(0), 111u);
    CHECK_EQUAL(call.argument(1), 222u);
    CHECK_EQUAL(call.bytesToPop(), 4u);
}

void cdeclLeavesArgumentsToCaller() {
    core::GuestMemory memory;
    memory.commit(0x1000, 0x1000);
    const KernelCall call(*findKernelExport(8), memory, 0x1800, 0, 0); // DbgPrint
    CHECK_EQUAL(call.bytesToPop(), 4u);
}

// Calls a kernel function the way the game would, with arguments on a stack
// in guest memory, and returns its result.
std::uint64_t callFunction(core::GuestMemory& memory, std::uint32_t ordinal,
                           std::initializer_list<std::uint32_t> arguments) {
    constexpr std::uint32_t kStack = 0x7000;
    std::uint32_t slot = kStack + 4;
    for (const std::uint32_t argument : arguments) {
        memory.write32(slot, argument);
        slot += 4;
    }
    KernelCall call(*findKernelExport(ordinal), memory, kStack, 0, 0);
    return findKernelExport(ordinal)->implementation(call);
}

// A loaded test XBE with the kernel installed, plus scratch memory at 0x1000-0x8000.
struct TestKernel {
    core::GuestMemory memory;
    TestKernel() {
        const xbe::XbeFile xbe(test_xbe::build());
        loadXbe(xbe, memory);
        installKernel(memory, xbe);
        memory.commit(0x1000, 0x7000);
    }
};

void convertsTimeToDateAndBack() {
    TestKernel kernel;
    // 2026-12-14 23:41:07.250 UTC, in 100 ns units since 1601.
    const std::uint64_t time = 134417652672500000ull;
    kernel.memory.write32(0x2000, static_cast<std::uint32_t>(time));
    kernel.memory.write32(0x2004, static_cast<std::uint32_t>(time >> 32));
    callFunction(kernel.memory, 305, {0x2000, 0x3000}); // RtlTimeToTimeFields

    CHECK_EQUAL(kernel.memory.read16(0x3000), std::uint16_t(2026));
    CHECK_EQUAL(kernel.memory.read16(0x3002), std::uint16_t(12));
    CHECK_EQUAL(kernel.memory.read16(0x3004), std::uint16_t(14));
    CHECK_EQUAL(kernel.memory.read16(0x3006), std::uint16_t(23));
    CHECK_EQUAL(kernel.memory.read16(0x3008), std::uint16_t(41));
    CHECK_EQUAL(kernel.memory.read16(0x300A), std::uint16_t(7));
    CHECK_EQUAL(kernel.memory.read16(0x300C), std::uint16_t(250));
    CHECK_EQUAL(kernel.memory.read16(0x300E), std::uint16_t(1)); // Monday

    callFunction(kernel.memory, 304, {0x3000, 0x4000}); // RtlTimeFieldsToTime
    const std::uint64_t back =
        kernel.memory.read32(0x4000) | (std::uint64_t(kernel.memory.read32(0x4004)) << 32);
    CHECK_EQUAL(back, time);
}

void reservesAndCommitsVirtualMemory() {
    TestKernel kernel;
    kernel.memory.write32(0x2000, 0);                    // Base address: anywhere
    kernel.memory.write32(0x2004, 0x18000);              // Size
    const auto status = callFunction(kernel.memory, 184, // NtAllocateVirtualMemory
                                     {0x2000, 0, 0x2004, 0x2000 /* reserve */, 4});
    CHECK_EQUAL(status, std::uint64_t(0));
    const std::uint32_t base = kernel.memory.read32(0x2000);
    CHECK(base >= 0x10000 && base % 0x10000 == 0);
    CHECK(!kernel.memory.isCommitted(base));

    kernel.memory.write32(0x2004, 0x1800);
    callFunction(kernel.memory, 184, {0x2000, 0, 0x2004, 0x1000 /* commit */, 4});
    CHECK(kernel.memory.isCommitted(base));
    CHECK(kernel.memory.isCommitted(base + 0x1000));
    CHECK(!kernel.memory.isCommitted(base + 0x2000));
}

void allocatesContiguousMemoryAbove2GiB() {
    TestKernel kernel;
    const auto address = static_cast<std::uint32_t>(
        callFunction(kernel.memory, 165, {0x3000})); // MmAllocateContiguousMemory
    CHECK(address >= 0x80000000u && address < 0x84000000u);
    CHECK(kernel.memory.isCommitted(address + 0x2FFF));
    CHECK_EQUAL(callFunction(kernel.memory, 180, {address}),
                std::uint64_t(0x3000)); // MmQueryAllocationSize
    CHECK_EQUAL(callFunction(kernel.memory, 173, {address}), std::uint64_t(address - 0x80000000u));
}

void initialisesAnsiString() {
    TestKernel kernel;
    const char text[] = "D:\\media";
    for (std::uint32_t i = 0; i < sizeof(text); ++i) {
        kernel.memory.write8(0x5000 + i, static_cast<std::uint8_t>(text[i]));
    }
    callFunction(kernel.memory, 289, {0x6000, 0x5000}); // RtlInitAnsiString
    CHECK_EQUAL(kernel.memory.read16(0x6000), std::uint16_t(sizeof(text) - 1));
    CHECK_EQUAL(kernel.memory.read32(0x6004), 0x5000u);
}

int main() {
    RUN_TEST(convertsTimeToDateAndBack);
    RUN_TEST(reservesAndCommitsVirtualMemory);
    RUN_TEST(allocatesContiguousMemoryAbove2GiB);
    RUN_TEST(initialisesAnsiString);
    RUN_TEST(exportTableIsSortedAndComplete);
    RUN_TEST(loaderCopiesHeadersAndSections);
    RUN_TEST(installFillsImportTable);
    RUN_TEST(installRejectsUnknownImports);
    RUN_TEST(readsStdcallArguments);
    RUN_TEST(readsFastcallArguments);
    RUN_TEST(cdeclLeavesArgumentsToCaller);
    return simple_test::finish();
}
