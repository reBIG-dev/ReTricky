// Kernel functions for memory: virtual memory, contiguous memory and the pool.

#include "kernel_context.h"
#include "kernel_functions.h"

#include "retricky/core/log.h"
#include "retricky/kernel/kernel.h"

#include <algorithm>

namespace retricky::kernel {

namespace {

constexpr std::uint32_t kPageSize = 0x1000;
constexpr std::uint32_t kReservationGranularity = 0x10000;

// Allocation types and states (MEM_*) and page protection (PAGE_*).
constexpr std::uint32_t kMemCommit = 0x1000;
constexpr std::uint32_t kMemReserve = 0x2000;
constexpr std::uint32_t kMemDecommit = 0x4000;
constexpr std::uint32_t kMemRelease = 0x8000;
constexpr std::uint32_t kMemFree = 0x10000;
constexpr std::uint32_t kMemPrivate = 0x20000;
constexpr std::uint32_t kPageNoAccess = 0x01;
constexpr std::uint32_t kPageReadWrite = 0x04;

// Bytes the GPU keeps at the very top of memory, below which its "instance
// memory" sits.
constexpr std::uint32_t kGpuInstancePadding = 0x10000;

std::uint32_t pageAlignDown(std::uint32_t value) {
    return value & ~(kPageSize - 1);
}

std::uint32_t pageAlignUp(std::uint64_t value) {
    return static_cast<std::uint32_t>((value + kPageSize - 1) & ~std::uint64_t(kPageSize - 1));
}

std::uint32_t allocateContiguous(std::uint32_t size, std::uint32_t lowestPhysical,
                                 std::uint32_t highestPhysical, std::uint32_t alignment) {
    const std::uint32_t lowest = kPhysicalMemoryBase + std::min(lowestPhysical, 0x0FFFFFFFu);
    const std::uint32_t highest = kPhysicalMemoryBase + std::min(highestPhysical, 0x0FFFFFFFu);
    const std::uint32_t pageSize = pageAlignUp(size);
    const auto address = context().physicalMemory.allocate(pageSize, std::max(alignment, kPageSize),
                                                           lowest, highest);
    if (!address) {
        return 0;
    }
    memory().commit(*address, pageSize);
    memory().fill(*address, pageSize, 0);
    return *address;
}

} // namespace

std::uint32_t allocateContiguousMemory(std::uint32_t size) {
    return allocateContiguous(size, 0, 0xFFFFFFFF, kPageSize);
}

// ---- Virtual memory ----

std::uint64_t NtAllocateVirtualMemory(KernelCall& call) {
    const std::uint32_t baseAddressInOut = call.argument(0);
    const std::uint32_t regionSizeInOut = call.argument(2);
    const std::uint32_t allocationType = call.argument(3);

    std::uint32_t base = memory().read32(baseAddressInOut);
    const std::uint32_t requestedSize = memory().read32(regionSizeInOut);
    if (requestedSize == 0) {
        return status::kInvalidParameter;
    }
    AddressAllocator& allocator = context().virtualMemory;

    if (base == 0 || (allocationType & kMemReserve) != 0) {
        // A new reservation, anywhere (base 0) or at the address asked for.
        const std::uint32_t size =
            (requestedSize + kReservationGranularity - 1) & ~(kReservationGranularity - 1);
        if (base == 0) {
            const auto found = allocator.allocate(size, kReservationGranularity);
            if (!found) {
                return status::kNoMemory;
            }

            base = *found;
        } else {
            base &= ~(kReservationGranularity - 1);
            if (!allocator.claim(base, size)) {
                return status::kConflictingAddresses;
            }
        }

        const std::uint32_t committedSize =
            (allocationType & kMemCommit) != 0 ? pageAlignUp(requestedSize) : size;
        if ((allocationType & kMemCommit) != 0) {
            memory().commit(base, committedSize);
        }

        memory().write32(baseAddressInOut, base);
        memory().write32(regionSizeInOut, committedSize);
        return status::kSuccess;
    }

    // Committing pages inside an existing reservation.
    const std::uint32_t start = pageAlignDown(base);
    const std::uint32_t size = pageAlignUp(std::uint64_t(base) + requestedSize) - start;
    const auto region = allocator.rangeContaining(start);
    if (!region || std::uint64_t(start) + size > std::uint64_t(region->first) + region->second) {
        return status::kConflictingAddresses;
    }
    memory().commit(start, size);
    memory().write32(baseAddressInOut, start);
    memory().write32(regionSizeInOut, size);
    return status::kSuccess;
}

std::uint64_t NtFreeVirtualMemory(KernelCall& call) {
    const std::uint32_t baseAddressInOut = call.argument(0);
    const std::uint32_t regionSizeInOut = call.argument(1);
    const std::uint32_t freeType = call.argument(2);

    const std::uint32_t base = pageAlignDown(memory().read32(baseAddressInOut));
    std::uint32_t size = pageAlignUp(memory().read32(regionSizeInOut));

    if ((freeType & kMemRelease) != 0) {
        size = context().virtualMemory.free(base);
        if (size == 0) {
            return status::kMemoryNotAllocated;
        }
    } else if ((freeType & kMemDecommit) == 0) {
        return status::kInvalidParameter;
    }
    memory().decommit(base, size);
    memory().write32(baseAddressInOut, base);
    memory().write32(regionSizeInOut, size);
    return status::kSuccess;
}

std::uint64_t NtQueryVirtualMemory(KernelCall& call) {
    const std::uint32_t address = pageAlignDown(call.argument(0));
    const std::uint32_t info = call.argument(1);

    // MEMORY_BASIC_INFORMATION: base, allocation base, allocation protection,
    // region size, state, protection, type.
    const auto region = context().virtualMemory.rangeContaining(address);
    if (!region) {
        memory().write32(info + 0, address);
        memory().write32(info + 4, 0);
        memory().write32(info + 8, 0);
        memory().write32(info + 12, kPageSize);
        memory().write32(info + 16, kMemFree);
        memory().write32(info + 20, kPageNoAccess);
        memory().write32(info + 24, 0);
        return status::kSuccess;
    }

    // The run of pages from address on that are all committed, or all not.
    const bool committed = memory().isCommitted(address);
    const std::uint32_t regionEnd = region->first + region->second;
    std::uint32_t end = address + kPageSize;
    while (end < regionEnd && memory().isCommitted(end) == committed) {
        end += kPageSize;
    }

    memory().write32(info + 0, address);
    memory().write32(info + 4, region->first);
    memory().write32(info + 8, kPageReadWrite);
    memory().write32(info + 12, end - address);
    memory().write32(info + 16, committed ? kMemCommit : kMemReserve);
    memory().write32(info + 20, committed ? kPageReadWrite : 0);
    memory().write32(info + 24, kMemPrivate);
    return status::kSuccess;
}

// ---- Contiguous (physical) memory ----

std::uint64_t MmAllocateContiguousMemory(KernelCall& call) {
    return allocateContiguous(call.argument(0), 0, 0xFFFFFFFF, kPageSize);
}

std::uint64_t MmAllocateContiguousMemoryEx(KernelCall& call) {
    // (size, lowest physical address, highest physical address, alignment, protection)
    return allocateContiguous(call.argument(0), call.argument(1), call.argument(2),
                              call.argument(3));
}

std::uint64_t MmFreeContiguousMemory(KernelCall& call) {
    const std::uint32_t base = call.argument(0);
    const std::uint32_t size = context().physicalMemory.free(base);
    memory().decommit(base, size);
    return 0;
}

std::uint64_t MmQueryAllocationSize(KernelCall& call) {
    const auto range = context().physicalMemory.rangeContaining(call.argument(0));
    return range ? range->second : 0;
}

std::uint64_t MmGetPhysicalAddress(KernelCall& call) {
    // Contiguous memory is the physical memory mapped at 0x80000000.
    const std::uint32_t address = call.argument(0);
    return address >= kPhysicalMemoryBase ? address - kPhysicalMemoryBase : address;
}

std::uint64_t MmQueryAddressProtect(KernelCall& call) {
    return memory().isCommitted(call.argument(0)) ? kPageReadWrite : kPageNoAccess;
}

std::uint64_t MmSetAddressProtect(KernelCall&) {
    // Protection (for example write-combined memory for the GPU) makes no
    // difference to the emulated memory.
    return 0;
}

std::uint64_t MmPersistContiguousMemory(KernelCall&) {
    // Keeping memory across a reboot into another program does not apply.
    return 0;
}

std::uint64_t MmLockUnlockBufferPages(KernelCall&) {
    return 0; // Emulated memory is never paged out.
}

std::uint64_t MmLockUnlockPhysicalPage(KernelCall&) {
    return 0;
}

std::uint64_t MmClaimGpuInstanceMemory(KernelCall& call) {
    // (size, padding bytes out). The GPU's instance memory is the size bytes
    // just below a reserved area at the top of physical memory; the kernel
    // returns the address where it ends.
    const std::uint32_t size = call.argument(0);
    const std::uint32_t paddingOut = call.argument(1);
    const std::uint32_t end = kPhysicalMemoryEnd - kGpuInstancePadding;
    const std::uint32_t start = end - pageAlignUp(size);
    if (context().physicalMemory.claim(start, kPhysicalMemoryEnd - start)) {
        memory().commit(start, kPhysicalMemoryEnd - start);
    }
    if (paddingOut != 0) {
        memory().write32(paddingOut, kGpuInstancePadding);
    }
    return end;
}

// ---- Pool ----

std::uint64_t ExAllocatePool(KernelCall& call) {
    return allocateContiguous(call.argument(0), 0, 0xFFFFFFFF, 16);
}

std::uint64_t ExAllocatePoolWithTag(KernelCall& call) {
    return allocateContiguous(call.argument(0), 0, 0xFFFFFFFF, 16);
}

std::uint64_t ExFreePool(KernelCall& call) {
    return MmFreeContiguousMemory(call);
}

std::uint64_t ExQueryPoolBlockSize(KernelCall& call) {
    return MmQueryAllocationSize(call);
}

} // namespace retricky::kernel
