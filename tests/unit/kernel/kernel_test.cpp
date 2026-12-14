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

int main() {
    RUN_TEST(exportTableIsSortedAndComplete);
    RUN_TEST(loaderCopiesHeadersAndSections);
    RUN_TEST(installFillsImportTable);
    RUN_TEST(installRejectsUnknownImports);
    RUN_TEST(readsStdcallArguments);
    RUN_TEST(readsFastcallArguments);
    RUN_TEST(cdeclLeavesArgumentsToCaller);
    return simple_test::finish();
}
