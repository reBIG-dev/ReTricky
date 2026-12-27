#include "retricky/kernel/kernel_exports.h"

#include "kernel_functions.h"

#include <algorithm>
#include <array>

namespace retricky::kernel {

namespace {

constexpr KernelExport function(std::uint32_t ordinal, std::string_view name,
                                CallingConvention convention, std::uint32_t argumentCount,
                                KernelFunction implementation = nullptr) {
    KernelExport entry;
    entry.ordinal = ordinal;
    entry.name = name;
    entry.kind = ExportKind::Function;
    entry.convention = convention;
    entry.argumentCount = argumentCount;
    entry.implementation = implementation;
    return entry;
}

constexpr KernelExport variable(std::uint32_t ordinal, std::string_view name, std::uint32_t size,
                                std::uint32_t initialValue) {
    KernelExport entry;
    entry.ordinal = ordinal;
    entry.name = name;
    entry.kind = ExportKind::Variable;
    entry.variableSize = size;
    entry.variableInitialValue = initialValue;
    return entry;
}

// Ordinal, name, calling convention and number of 32-bit arguments.
// The last column is the runtime's version of the function (kernel_functions.h).
// A function without one stops the game with a clear message the first time it
// is called (see kernel.cpp).
// clang-format off
const std::array kExports = {
    function(  1, "AvGetSavedDataAddress", CallingConvention::Stdcall, 0),
    function(  2, "AvSendTVEncoderOption", CallingConvention::Stdcall, 4),
    function(  3, "AvSetDisplayMode", CallingConvention::Stdcall, 6),
    function(  4, "AvSetSavedDataAddress", CallingConvention::Stdcall, 1),

    function(  8, "DbgPrint", CallingConvention::Cdecl, 1, DbgPrint),

    function( 14, "ExAllocatePool", CallingConvention::Stdcall, 1, ExAllocatePool),
    function( 15, "ExAllocatePoolWithTag", CallingConvention::Stdcall, 2, ExAllocatePoolWithTag),
    variable( 16, "ExEventObjectType", 64, 0), // Object type descriptor
    function( 17, "ExFreePool", CallingConvention::Stdcall, 1, ExFreePool),
    function( 23, "ExQueryPoolBlockSize", CallingConvention::Stdcall, 1, ExQueryPoolBlockSize),
    function( 24, "ExQueryNonVolatileSetting", CallingConvention::Stdcall, 5, ExQueryNonVolatileSetting),

    variable( 40, "HalDiskCachePartitionCount", 4, 3), // The console has 3 hard-disk cache partitions
    function( 44, "HalGetInterruptVector", CallingConvention::Stdcall, 2),
    function( 47, "HalRegisterShutdownNotification", CallingConvention::Stdcall, 2, HalRegisterShutdownNotification),
    function( 49, "HalReturnToFirmware", CallingConvention::Stdcall, 1, HalReturnToFirmware),

    function( 65, "IoCreateDevice", CallingConvention::Stdcall, 6),
    function( 67, "IoCreateSymbolicLink", CallingConvention::Stdcall, 2, IoCreateSymbolicLink),
    function( 69, "IoDeleteSymbolicLink", CallingConvention::Stdcall, 1, IoDeleteSymbolicLink),
    function( 74, "IoInvalidDeviceRequest", CallingConvention::Stdcall, 2),
    function( 81, "IoStartNextPacket", CallingConvention::Stdcall, 1),
    function( 83, "IoStartPacket", CallingConvention::Stdcall, 3),
    function( 87, "IofCompleteRequest", CallingConvention::Fastcall, 2),
    function( 91, "IoDismountVolumeByName", CallingConvention::Stdcall, 1, IoDismountVolumeByName),

    function( 95, "KeBugCheck", CallingConvention::Stdcall, 1, KeBugCheck),
    function( 97, "KeCancelTimer", CallingConvention::Stdcall, 1, KeCancelTimer),
    function( 98, "KeConnectInterrupt", CallingConvention::Stdcall, 1),
    function( 99, "KeDelayExecutionThread", CallingConvention::Stdcall, 3, KeDelayExecutionThread),
    function(100, "KeDisconnectInterrupt", CallingConvention::Stdcall, 1),
    function(107, "KeInitializeDpc", CallingConvention::Stdcall, 3, KeInitializeDpc),
    function(109, "KeInitializeInterrupt", CallingConvention::Stdcall, 7),
    function(113, "KeInitializeTimerEx", CallingConvention::Stdcall, 2, KeInitializeTimerEx),
    function(119, "KeInsertQueueDpc", CallingConvention::Stdcall, 3, KeInsertQueueDpc),
    function(125, "KeQueryInterruptTime", CallingConvention::Stdcall, 0, KeQueryInterruptTime),
    function(128, "KeQuerySystemTime", CallingConvention::Stdcall, 1, KeQuerySystemTime),
    function(129, "KeRaiseIrqlToDpcLevel", CallingConvention::Stdcall, 0, KeRaiseIrqlToDpcLevel),
    function(137, "KeRemoveQueueDpc", CallingConvention::Stdcall, 1, KeRemoveQueueDpc),
    function(139, "KeRestoreFloatingPointState", CallingConvention::Stdcall, 1),
    function(142, "KeSaveFloatingPointState", CallingConvention::Stdcall, 1),
    function(143, "KeSetBasePriorityThread", CallingConvention::Stdcall, 2, KeSetBasePriorityThread),
    function(145, "KeSetEvent", CallingConvention::Stdcall, 3, KeSetEvent),
    function(149, "KeSetTimer", CallingConvention::Stdcall, 4, KeSetTimer),
    function(150, "KeSetTimerEx", CallingConvention::Stdcall, 5, KeSetTimerEx),
    function(151, "KeStallExecutionProcessor", CallingConvention::Stdcall, 1, KeStallExecutionProcessor),
    function(153, "KeSynchronizeExecution", CallingConvention::Stdcall, 3),
    variable(156, "KeTickCount", 4, 0), // Milliseconds since the console started
    function(158, "KeWaitForMultipleObjects", CallingConvention::Stdcall, 8, KeWaitForMultipleObjects),
    function(159, "KeWaitForSingleObject", CallingConvention::Stdcall, 5, KeWaitForSingleObject),
    function(160, "KfRaiseIrql", CallingConvention::Fastcall, 1, KfRaiseIrql),
    function(161, "KfLowerIrql", CallingConvention::Fastcall, 1, KfLowerIrql),

    variable(164, "LaunchDataPage", 4, 0), // No launch data: the game was started normally

    function(165, "MmAllocateContiguousMemory", CallingConvention::Stdcall, 1, MmAllocateContiguousMemory),
    function(166, "MmAllocateContiguousMemoryEx", CallingConvention::Stdcall, 5, MmAllocateContiguousMemoryEx),
    function(168, "MmClaimGpuInstanceMemory", CallingConvention::Stdcall, 2, MmClaimGpuInstanceMemory),
    function(171, "MmFreeContiguousMemory", CallingConvention::Stdcall, 1, MmFreeContiguousMemory),
    function(173, "MmGetPhysicalAddress", CallingConvention::Stdcall, 1, MmGetPhysicalAddress),
    function(175, "MmLockUnlockBufferPages", CallingConvention::Stdcall, 3, MmLockUnlockBufferPages),
    function(176, "MmLockUnlockPhysicalPage", CallingConvention::Stdcall, 2, MmLockUnlockPhysicalPage),
    function(178, "MmPersistContiguousMemory", CallingConvention::Stdcall, 3, MmPersistContiguousMemory),
    function(179, "MmQueryAddressProtect", CallingConvention::Stdcall, 1, MmQueryAddressProtect),
    function(180, "MmQueryAllocationSize", CallingConvention::Stdcall, 1, MmQueryAllocationSize),
    function(182, "MmSetAddressProtect", CallingConvention::Stdcall, 3, MmSetAddressProtect),

    function(184, "NtAllocateVirtualMemory", CallingConvention::Stdcall, 5, NtAllocateVirtualMemory),
    function(186, "NtClearEvent", CallingConvention::Stdcall, 1, NtClearEvent),
    function(187, "NtClose", CallingConvention::Stdcall, 1, NtClose),
    function(189, "NtCreateEvent", CallingConvention::Stdcall, 4, NtCreateEvent),
    function(190, "NtCreateFile", CallingConvention::Stdcall, 9, NtCreateFile),
    function(196, "NtDeviceIoControlFile", CallingConvention::Stdcall, 10, NtDeviceIoControlFile),
    function(198, "NtFlushBuffersFile", CallingConvention::Stdcall, 2, NtFlushBuffersFile),
    function(199, "NtFreeVirtualMemory", CallingConvention::Stdcall, 3, NtFreeVirtualMemory),
    function(200, "NtFsControlFile", CallingConvention::Stdcall, 10, NtFsControlFile),
    function(202, "NtOpenFile", CallingConvention::Stdcall, 6, NtOpenFile),
    function(203, "NtOpenSymbolicLinkObject", CallingConvention::Stdcall, 2, NtOpenSymbolicLinkObject),
    function(205, "NtPulseEvent", CallingConvention::Stdcall, 2),
    function(207, "NtQueryDirectoryFile", CallingConvention::Stdcall, 10, NtQueryDirectoryFile),
    function(211, "NtQueryInformationFile", CallingConvention::Stdcall, 5, NtQueryInformationFile),
    function(215, "NtQuerySymbolicLinkObject", CallingConvention::Stdcall, 3, NtQuerySymbolicLinkObject),
    function(217, "NtQueryVirtualMemory", CallingConvention::Stdcall, 2, NtQueryVirtualMemory),
    function(218, "NtQueryVolumeInformationFile", CallingConvention::Stdcall, 5, NtQueryVolumeInformationFile),
    function(219, "NtReadFile", CallingConvention::Stdcall, 8, NtReadFile),
    function(224, "NtResumeThread", CallingConvention::Stdcall, 2, NtResumeThread),
    function(225, "NtSetEvent", CallingConvention::Stdcall, 2, NtSetEvent),
    function(226, "NtSetInformationFile", CallingConvention::Stdcall, 5, NtSetInformationFile),
    function(233, "NtWaitForSingleObject", CallingConvention::Stdcall, 3, NtWaitForSingleObject),
    function(234, "NtWaitForSingleObjectEx", CallingConvention::Stdcall, 4, NtWaitForSingleObjectEx),
    function(235, "NtWaitForMultipleObjectsEx", CallingConvention::Stdcall, 6, NtWaitForMultipleObjectsEx),
    function(236, "NtWriteFile", CallingConvention::Stdcall, 8, NtWriteFile),

    function(246, "ObReferenceObjectByHandle", CallingConvention::Stdcall, 3, ObReferenceObjectByHandle),
    function(250, "ObfDereferenceObject", CallingConvention::Fastcall, 1, ObfDereferenceObject),

    function(255, "PsCreateSystemThreadEx", CallingConvention::Stdcall, 10, PsCreateSystemThreadEx),
    function(258, "PsTerminateSystemThread", CallingConvention::Stdcall, 1, PsTerminateSystemThread),
    variable(259, "PsThreadObjectType", 64, 0), // Object type descriptor

    function(269, "RtlCompareMemoryUlong", CallingConvention::Stdcall, 3, RtlCompareMemoryUlong),
    function(277, "RtlEnterCriticalSection", CallingConvention::Stdcall, 1, RtlEnterCriticalSection),
    function(279, "RtlEqualString", CallingConvention::Stdcall, 3, RtlEqualString),
    function(289, "RtlInitAnsiString", CallingConvention::Stdcall, 2, RtlInitAnsiString),
    function(291, "RtlInitializeCriticalSection", CallingConvention::Stdcall, 1, RtlInitializeCriticalSection),
    function(294, "RtlLeaveCriticalSection", CallingConvention::Stdcall, 1, RtlLeaveCriticalSection),
    function(301, "RtlNtStatusToDosError", CallingConvention::Stdcall, 1, RtlNtStatusToDosError),
    function(302, "RtlRaiseException", CallingConvention::Stdcall, 1),
    function(304, "RtlTimeFieldsToTime", CallingConvention::Stdcall, 2, RtlTimeFieldsToTime),
    function(305, "RtlTimeToTimeFields", CallingConvention::Stdcall, 2, RtlTimeToTimeFields),
    function(312, "RtlUnwind", CallingConvention::Stdcall, 4),

    variable(322, "XboxHardwareInfo", 8, 0), // Hardware flags and chip revisions
    variable(323, "XboxHDKey", 16, 0), // Per-console hard-disk key
    variable(325, "XboxSignatureKey", 16, 0), // Per-console signature key

    function(327, "XeLoadSection", CallingConvention::Stdcall, 1, XeLoadSection),
    function(328, "XeUnloadSection", CallingConvention::Stdcall, 1, XeUnloadSection),

    function(335, "XcSHAInit", CallingConvention::Stdcall, 1, XcSHAInit),
    function(336, "XcSHAUpdate", CallingConvention::Stdcall, 3, XcSHAUpdate),
    function(337, "XcSHAFinal", CallingConvention::Stdcall, 2, XcSHAFinal),

    variable(356, "HalBootSMCVideoMode", 4, 0), // Video mode the console booted in
    function(358, "HalIsResetOrShutdownPending", CallingConvention::Stdcall, 0, HalIsResetOrShutdownPending),

    function(359, "IoMarkIrpMustComplete", CallingConvention::Stdcall, 1),

    function(360, "HalInitiateShutdown", CallingConvention::Stdcall, 0, HalInitiateShutdown),
};
// clang-format on

} // namespace

std::span<const KernelExport> kernelExports() {
    return kExports;
}

const KernelExport* findKernelExport(std::uint32_t ordinal) {
    const auto found = std::lower_bound(
        kExports.begin(), kExports.end(), ordinal,
        [](const KernelExport& entry, std::uint32_t value) { return entry.ordinal < value; });
    return (found != kExports.end() && found->ordinal == ordinal) ? &*found : nullptr;
}

std::uint32_t KernelCall::argument(std::uint32_t index) const {
    // The return address is at the top of the stack; stack arguments follow it.
    std::uint32_t stackIndex = index;
    if (function_.convention == CallingConvention::Fastcall) {
        if (index == 0) {
            return ecx_;
        }
        if (index == 1) {
            return edx_;
        }
        stackIndex = index - 2;
    }
    return memory_.read32(stackPointer_ + 4 + 4 * stackIndex);
}

std::uint32_t KernelCall::bytesToPop() const {
    switch (function_.convention) {
    case CallingConvention::Stdcall:
        return 4 + 4 * function_.argumentCount;
    case CallingConvention::Fastcall:
        return 4 + 4 * (function_.argumentCount > 2 ? function_.argumentCount - 2 : 0);
    case CallingConvention::Cdecl:
        return 4;
    }
    return 4;
}

} // namespace retricky::kernel
