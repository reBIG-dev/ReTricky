#include "retricky/kernel/guest_layout.h"
#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/kernel.h"
#include "retricky/kernel/kernel_exports.h"
#include "retricky/kernel/xbe_loader.h"

#include "simple_test.h"
#include "test_xbe_builder.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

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

// ---- Files ----

namespace {

// A temporary disc folder holding data/config/game.cfg ("config"), and an
// empty user-data folder, removed again at the end of the test.
struct TestDrives {
    std::filesystem::path root = std::filesystem::temp_directory_path() / "retricky_kernel_test";
    TestDrives() {
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root / "disc" / "data" / "config");
        std::ofstream(root / "disc" / "data" / "config" / "game.cfg") << "config";
        mountFolders(root / "disc", root / "user-data");
    }
    ~TestDrives() {
        std::error_code error;
        std::filesystem::remove_all(root, error);
    }
};

void writeText(core::GuestMemory& memory, std::uint32_t address, const std::string& text) {
    for (std::uint32_t i = 0; i < text.size(); ++i) {
        memory.write8(address + i, static_cast<std::uint8_t>(text[i]));
    }
}

std::string readText(core::GuestMemory& memory, std::uint32_t address, std::uint32_t length) {
    std::string text;
    for (std::uint32_t i = 0; i < length; ++i) {
        text += static_cast<char>(memory.read8(address + i));
    }
    return text;
}

// Puts a counted string at stringAddress (text right after it) and returns its address.
std::uint32_t writeCountedString(core::GuestMemory& memory, std::uint32_t stringAddress,
                                 const std::string& text) {
    const auto length = static_cast<std::uint16_t>(text.size());
    memory.write16(stringAddress, length);
    memory.write16(stringAddress + 2, length);
    memory.write32(stringAddress + 4, stringAddress + 8);
    writeText(memory, stringAddress + 8, text);
    return stringAddress;
}

// Object attributes naming path, at 0x4000 (name string at 0x4100).
constexpr std::uint32_t kObjectAttributes = 0x4000;
std::uint32_t objectAttributesFor(core::GuestMemory& memory, const std::string& path) {
    memory.write32(kObjectAttributes, 0);
    memory.write32(kObjectAttributes + 4, writeCountedString(memory, 0x4100, path));
    memory.write32(kObjectAttributes + 8, 0);
    return kObjectAttributes;
}

constexpr std::uint32_t kHandleOut = 0x3000;
constexpr std::uint32_t kIoStatus = 0x3008;
constexpr std::uint32_t kBuffer = 0x5000;

constexpr std::uint32_t kGenericRead = 0x80000000;
constexpr std::uint32_t kGenericWrite = 0x40000000;
constexpr std::uint32_t kOpenIf = 3;
constexpr std::uint32_t kCreate = 2;
constexpr std::uint32_t kDirectoryFile = 0x1;

std::uint64_t createFile(core::GuestMemory& memory, const std::string& path, std::uint32_t access,
                         std::uint32_t disposition, std::uint32_t options) {
    return callFunction(memory, 190, // NtCreateFile
                        {kHandleOut, access, objectAttributesFor(memory, path), kIoStatus, 0, 0x80,
                         0, disposition, options});
}

} // namespace

void opensAndReadsDiscFiles() {
    TestKernel kernel;
    TestDrives drives;
    auto& memory = kernel.memory;

    const auto opened = callFunction(
        memory, 202, // NtOpenFile
        {kHandleOut, kGenericRead, objectAttributesFor(memory, "\\??\\D:\\DATA\\Config\\GAME.cfg"),
         kIoStatus, 1, 0x40});
    CHECK_EQUAL(opened, std::uint64_t(0));
    CHECK_EQUAL(memory.read32(kIoStatus + 4), 1u); // Opened
    const std::uint32_t handle = memory.read32(kHandleOut);

    // NtReadFile(handle, event, APC, APC context, I/O status, buffer, length, offset)
    CHECK_EQUAL(callFunction(memory, 219, {handle, 0, 0, 0, kIoStatus, kBuffer, 100, 0}),
                std::uint64_t(0));
    CHECK_EQUAL(memory.read32(kIoStatus + 4), 6u);
    CHECK(readText(memory, kBuffer, 6) == "config");
    CHECK_EQUAL(callFunction(memory, 219, {handle, 0, 0, 0, kIoStatus, kBuffer, 100, 0}),
                std::uint64_t(0xC0000011)); // End of file

    // Reading from an offset.
    memory.write32(0x3010, 3);
    memory.write32(0x3014, 0);
    callFunction(memory, 219, {handle, 0, 0, 0, kIoStatus, kBuffer, 2, 0x3010});
    CHECK(readText(memory, kBuffer, 2) == "fi");

    // NtQueryInformationFile(handle, I/O status, buffer, length, class 5 = standard)
    CHECK_EQUAL(callFunction(memory, 211, {handle, kIoStatus, kBuffer, 0x18, 5}), std::uint64_t(0));
    CHECK_EQUAL(memory.read32(kBuffer + 8), 6u); // End of file

    // Writing to the disc is refused.
    CHECK_EQUAL(callFunction(memory, 236, {handle, 0, 0, 0, kIoStatus, kBuffer, 1, 0}),
                std::uint64_t(0xC0000022));

    CHECK_EQUAL(callFunction(memory, 187, {handle}), std::uint64_t(0)); // NtClose
    CHECK_EQUAL(callFunction(memory, 187, {handle}), std::uint64_t(0xC0000008));

    CHECK_EQUAL(
        callFunction(memory, 202,
                     {kHandleOut, kGenericRead,
                      objectAttributesFor(memory, "\\??\\D:\\missing.txt"), kIoStatus, 1, 0x40}),
        std::uint64_t(0xC0000034)); // Object name not found
}

void writesSavesThroughDriveLetters() {
    TestKernel kernel;
    TestDrives drives;
    auto& memory = kernel.memory;

    // The game links T: to its save folder, then creates the folders and a file.
    callFunction(
        memory, 67, // IoCreateSymbolicLink
        {writeCountedString(memory, 0x6000, "\\??\\T:"),
         writeCountedString(memory, 0x6100, "\\Device\\Harddisk0\\Partition1\\TDATA\\45410004")});
    CHECK_EQUAL(createFile(memory, "\\Device\\Harddisk0\\Partition1\\TDATA", kGenericRead, kOpenIf,
                           kDirectoryFile),
                std::uint64_t(0));
    CHECK_EQUAL(createFile(memory, "\\??\\T:", kGenericRead, kOpenIf, kDirectoryFile),
                std::uint64_t(0));
    const std::uint32_t folder = memory.read32(kHandleOut);

    CHECK_EQUAL(createFile(memory, "\\??\\T:\\save.dat", kGenericWrite, kCreate, 0),
                std::uint64_t(0));
    CHECK_EQUAL(memory.read32(kIoStatus + 4), 2u); // Created
    const std::uint32_t file = memory.read32(kHandleOut);
    writeText(memory, kBuffer, "hello");
    CHECK_EQUAL(callFunction(memory, 236, {file, 0, 0, 0, kIoStatus, kBuffer, 5, 0}),
                std::uint64_t(0));
    callFunction(memory, 187, {file});

    const auto hostFile =
        drives.root / "user-data" / "harddisk" / "partition1" / "TDATA" / "45410004" / "save.dat";
    std::ifstream saved(hostFile, std::ios::binary);
    std::stringstream contents;
    contents << saved.rdbuf();
    CHECK(contents.str() == "hello");

    // Creating it again fails: it exists.
    CHECK_EQUAL(createFile(memory, "\\??\\T:\\save.dat", kGenericWrite, kCreate, 0),
                std::uint64_t(0xC0000035));

    // List the folder: NtQueryDirectoryFile(handle, event, APC, APC context, I/O
    // status, buffer, length, class 1, pattern, restart)
    const std::uint32_t pattern = writeCountedString(memory, 0x6200, "*.DAT");
    CHECK_EQUAL(
        callFunction(memory, 207, {folder, 0, 0, 0, kIoStatus, kBuffer, 0x100, 1, pattern, 1}),
        std::uint64_t(0));
    CHECK_EQUAL(memory.read32(kBuffer + 0x28), 5u); // Size
    CHECK_EQUAL(memory.read32(kBuffer + 0x3C), 8u); // Name length
    CHECK(readText(memory, kBuffer + 0x40, 8) == "save.dat");
    CHECK_EQUAL(callFunction(memory, 207, {folder, 0, 0, 0, kIoStatus, kBuffer, 0x100, 1, 0, 0}),
                std::uint64_t(0x80000006)); // No more files
    callFunction(memory, 187, {folder});
}

int main() {
    RUN_TEST(convertsTimeToDateAndBack);
    RUN_TEST(reservesAndCommitsVirtualMemory);
    RUN_TEST(allocatesContiguousMemoryAbove2GiB);
    RUN_TEST(initialisesAnsiString);
    RUN_TEST(opensAndReadsDiscFiles);
    RUN_TEST(writesSavesThroughDriveLetters);
    RUN_TEST(exportTableIsSortedAndComplete);
    RUN_TEST(loaderCopiesHeadersAndSections);
    RUN_TEST(installFillsImportTable);
    RUN_TEST(installRejectsUnknownImports);
    RUN_TEST(readsStdcallArguments);
    RUN_TEST(readsFastcallArguments);
    RUN_TEST(cdeclLeavesArgumentsToCaller);
    return simple_test::finish();
}
