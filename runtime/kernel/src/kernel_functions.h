// The kernel functions ReTricky implements, by the Xbox kernel's own names.
// Each takes the call's arguments and returns what the game gets back in eax
// (and edx). The export table (kernel_exports.cpp) points to these.
#pragma once

#include "retricky/kernel/kernel_exports.h"

#include <cstdint>

namespace retricky::kernel {

// threads.cpp
std::uint64_t PsCreateSystemThreadEx(KernelCall& call);
std::uint64_t PsTerminateSystemThread(KernelCall& call);
std::uint64_t NtResumeThread(KernelCall& call);
std::uint64_t KeSetBasePriorityThread(KernelCall& call);
std::uint64_t KeDelayExecutionThread(KernelCall& call);
std::uint64_t KeRaiseIrqlToDpcLevel(KernelCall& call);
std::uint64_t KfRaiseIrql(KernelCall& call);
std::uint64_t KfLowerIrql(KernelCall& call);

// sync.cpp
std::uint64_t NtClose(KernelCall& call);
std::uint64_t ObReferenceObjectByHandle(KernelCall& call);
std::uint64_t ObfDereferenceObject(KernelCall& call);
std::uint64_t NtCreateEvent(KernelCall& call);
std::uint64_t NtSetEvent(KernelCall& call);
std::uint64_t NtClearEvent(KernelCall& call);
std::uint64_t KeSetEvent(KernelCall& call);
std::uint64_t NtWaitForSingleObject(KernelCall& call);
std::uint64_t NtWaitForSingleObjectEx(KernelCall& call);
std::uint64_t NtWaitForMultipleObjectsEx(KernelCall& call);
std::uint64_t KeWaitForSingleObject(KernelCall& call);
std::uint64_t KeWaitForMultipleObjects(KernelCall& call);
std::uint64_t RtlInitializeCriticalSection(KernelCall& call);
std::uint64_t RtlEnterCriticalSection(KernelCall& call);
std::uint64_t RtlLeaveCriticalSection(KernelCall& call);

// memory.cpp
std::uint64_t NtAllocateVirtualMemory(KernelCall& call);
std::uint64_t NtFreeVirtualMemory(KernelCall& call);
std::uint64_t NtQueryVirtualMemory(KernelCall& call);
std::uint64_t MmAllocateContiguousMemory(KernelCall& call);
std::uint64_t MmAllocateContiguousMemoryEx(KernelCall& call);
std::uint64_t MmFreeContiguousMemory(KernelCall& call);
std::uint64_t MmQueryAllocationSize(KernelCall& call);
std::uint64_t MmGetPhysicalAddress(KernelCall& call);
std::uint64_t MmQueryAddressProtect(KernelCall& call);
std::uint64_t MmSetAddressProtect(KernelCall& call);
std::uint64_t MmPersistContiguousMemory(KernelCall& call);
std::uint64_t MmLockUnlockBufferPages(KernelCall& call);
std::uint64_t MmLockUnlockPhysicalPage(KernelCall& call);
std::uint64_t MmClaimGpuInstanceMemory(KernelCall& call);
std::uint64_t ExAllocatePool(KernelCall& call);
std::uint64_t ExAllocatePoolWithTag(KernelCall& call);
std::uint64_t ExFreePool(KernelCall& call);
std::uint64_t ExQueryPoolBlockSize(KernelCall& call);

// misc.cpp
std::uint64_t KeQuerySystemTime(KernelCall& call);
std::uint64_t KeQueryInterruptTime(KernelCall& call);
std::uint64_t KeStallExecutionProcessor(KernelCall& call);
std::uint64_t RtlTimeToTimeFields(KernelCall& call);
std::uint64_t RtlTimeFieldsToTime(KernelCall& call);
std::uint64_t RtlInitAnsiString(KernelCall& call);
std::uint64_t RtlEqualString(KernelCall& call);
std::uint64_t RtlCompareMemoryUlong(KernelCall& call);
std::uint64_t RtlNtStatusToDosError(KernelCall& call);
std::uint64_t DbgPrint(KernelCall& call);
std::uint64_t KeBugCheck(KernelCall& call);
std::uint64_t HalReturnToFirmware(KernelCall& call);
std::uint64_t HalInitiateShutdown(KernelCall& call);
std::uint64_t HalIsResetOrShutdownPending(KernelCall& call);
std::uint64_t HalRegisterShutdownNotification(KernelCall& call);
std::uint64_t XeLoadSection(KernelCall& call);
std::uint64_t XeUnloadSection(KernelCall& call);

// timers_dpcs.cpp
std::uint64_t KeInitializeDpc(KernelCall& call);
std::uint64_t KeInsertQueueDpc(KernelCall& call);
std::uint64_t KeRemoveQueueDpc(KernelCall& call);
std::uint64_t KeInitializeTimerEx(KernelCall& call);
std::uint64_t KeSetTimer(KernelCall& call);
std::uint64_t KeSetTimerEx(KernelCall& call);
std::uint64_t KeCancelTimer(KernelCall& call);

// files.cpp
std::uint64_t NtCreateFile(KernelCall& call);
std::uint64_t NtOpenFile(KernelCall& call);
std::uint64_t NtReadFile(KernelCall& call);
std::uint64_t NtWriteFile(KernelCall& call);
std::uint64_t NtFlushBuffersFile(KernelCall& call);
std::uint64_t NtQueryInformationFile(KernelCall& call);
std::uint64_t NtSetInformationFile(KernelCall& call);
std::uint64_t NtQueryVolumeInformationFile(KernelCall& call);
std::uint64_t NtQueryDirectoryFile(KernelCall& call);
std::uint64_t NtDeviceIoControlFile(KernelCall& call);
std::uint64_t NtFsControlFile(KernelCall& call);
std::uint64_t IoCreateSymbolicLink(KernelCall& call);
std::uint64_t IoDeleteSymbolicLink(KernelCall& call);
std::uint64_t NtOpenSymbolicLinkObject(KernelCall& call);
std::uint64_t NtQuerySymbolicLinkObject(KernelCall& call);
std::uint64_t IoDismountVolumeByName(KernelCall& call);

// console_settings.cpp
std::uint64_t ExQueryNonVolatileSetting(KernelCall& call);

// crypto.cpp
std::uint64_t XcSHAInit(KernelCall& call);
std::uint64_t XcSHAUpdate(KernelCall& call);
std::uint64_t XcSHAFinal(KernelCall& call);

} // namespace retricky::kernel
