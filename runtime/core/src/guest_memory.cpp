#include "retricky/core/guest_memory.h"

#include "retricky/core/log.h"

#include <algorithm>
#include <cstring>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace retricky::core {

namespace {

constexpr std::uint64_t kPageCount = GuestMemory::kAddressSpaceSize / GuestMemory::kPageSize;

struct PageRange {
    std::uint64_t firstPage = 0;
    std::uint64_t pageCount = 0;
};

// The whole pages touched by [address, address + size).
PageRange pagesOf(std::uint32_t address, std::uint32_t size) {
    const std::uint64_t first = address / GuestMemory::kPageSize;
    const std::uint64_t end =
        (std::uint64_t(address) + size + GuestMemory::kPageSize - 1) / GuestMemory::kPageSize;
    return {first, end - first};
}

#if !defined(_WIN32)
// The host's page size. Guest pages are 4 KiB like on the Xbox, but some hosts
// (Apple Silicon Macs) use 16 KiB pages, and the host can only change memory
// protection a whole host page at a time.
std::uint64_t hostPageSize() {
    static const std::uint64_t size = static_cast<std::uint64_t>(sysconf(_SC_PAGESIZE));
    return size;
}

std::uint64_t roundDown(std::uint64_t value, std::uint64_t step) {
    return value / step * step;
}

std::uint64_t roundUp(std::uint64_t value, std::uint64_t step) {
    return (value + step - 1) / step * step;
}
#endif

} // namespace

GuestMemory::GuestMemory() : committedPages_(kPageCount, false) {
#if defined(_WIN32)
    void* block = VirtualAlloc(nullptr, kAddressSpaceSize, MEM_RESERVE, PAGE_NOACCESS);
    if (block == nullptr) {
        throw GuestMemoryError("Could not reserve 4 GiB of address space for the game "
                               "(Windows error " +
                               std::to_string(GetLastError()) + ")");
    }
#else
    void* block = mmap(nullptr, kAddressSpaceSize, PROT_NONE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (block == MAP_FAILED) {
        throw GuestMemoryError("Could not reserve 4 GiB of address space for the game");
    }
#endif
    base_ = static_cast<std::byte*>(block);
}

GuestMemory::~GuestMemory() {
#if defined(_WIN32)
    VirtualFree(base_, 0, MEM_RELEASE);
#else
    munmap(base_, kAddressSpaceSize);
#endif
}

void GuestMemory::commit(std::uint32_t address, std::uint32_t size) {
    if (size == 0) {
        return;
    }
    const PageRange pages = pagesOf(address, size);
    const std::uint64_t startOffset = pages.firstPage * kPageSize;
    const std::uint64_t endOffset = startOffset + pages.pageCount * kPageSize;
#if defined(_WIN32)
    const bool ok = VirtualAlloc(base_ + startOffset, endOffset - startOffset, MEM_COMMIT,
                                 PAGE_READWRITE) != nullptr;
#else
    // Opens the whole host pages around the range. Guest pages that share a host
    // page but were not committed stay unusable: every access checks committedPages_.
    const std::uint64_t hostStart = roundDown(startOffset, hostPageSize());
    const std::uint64_t hostEnd = roundUp(endOffset, hostPageSize());
    const bool ok = mprotect(base_ + hostStart, hostEnd - hostStart, PROT_READ | PROT_WRITE) == 0;
#endif
    const std::size_t bytes = endOffset - startOffset;
    if (!ok) {
        throw GuestMemoryError("Out of memory: could not commit " + std::to_string(bytes) +
                               " bytes at guest address " + hex32(address));
    }
    for (std::uint64_t page = 0; page < pages.pageCount; ++page) {
        committedPages_[pages.firstPage + page] = true;
    }
}

void GuestMemory::decommit(std::uint32_t address, std::uint32_t size) {
    if (size == 0) {
        return;
    }
    const PageRange pages = pagesOf(address, size);
    for (std::uint64_t page = 0; page < pages.pageCount; ++page) {
        committedPages_[pages.firstPage + page] = false;
    }
#if defined(_WIN32)
    VirtualFree(base_ + pages.firstPage * kPageSize, pages.pageCount * kPageSize, MEM_DECOMMIT);
#else
    // A host page can be given back only when none of its guest pages is still
    // committed. Guest pages in a host page that stays get zeroed instead, so
    // they start as zeros when committed again, as they would on the Xbox.
    const std::uint64_t guestPagesPerHostPage = hostPageSize() / kPageSize;
    for (std::uint64_t page = pages.firstPage; page < pages.firstPage + pages.pageCount;) {
        const std::uint64_t hostFirst = roundDown(page, guestPagesPerHostPage);
        const std::uint64_t hostEnd = hostFirst + guestPagesPerHostPage;
        bool hostPageStillUsed = false;
        for (std::uint64_t other = hostFirst; other < hostEnd; ++other) {
            hostPageStillUsed = hostPageStillUsed || committedPages_[other];
        }
        const std::uint64_t rangeEnd = std::min(hostEnd, pages.firstPage + pages.pageCount);
        if (hostPageStillUsed) {
            std::memset(base_ + page * kPageSize, 0, (rangeEnd - page) * kPageSize);
        } else {
            // Replacing the page with a fresh one frees its memory and zeroes it.
            mmap(base_ + hostFirst * kPageSize, hostPageSize(), PROT_NONE,
                 MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0);
        }
        page = rangeEnd;
    }
#endif
}

bool GuestMemory::isCommitted(std::uint32_t address) const {
    return committedPages_[address / kPageSize];
}

bool GuestMemory::isRangeCommitted(std::uint32_t address, std::uint32_t size) const {
    if (size == 0) {
        return true;
    }
    if (std::uint64_t(address) + size > kAddressSpaceSize) {
        return false;
    }
    const PageRange pages = pagesOf(address, size);
    for (std::uint64_t page = 0; page < pages.pageCount; ++page) {
        if (!committedPages_[pages.firstPage + page]) {
            return false;
        }
    }
    return true;
}

void GuestMemory::requireCommitted(std::uint32_t address, std::uint32_t size) const {
    if (!isRangeCommitted(address, size)) {
        throw GuestMemoryError("Guest memory at " + hex32(address) + " (" + std::to_string(size) +
                               " bytes) is not committed");
    }
}

std::uint8_t GuestMemory::read8(std::uint32_t address) const {
    requireCommitted(address, 1);
    return static_cast<std::uint8_t>(base_[address]);
}

// The Xbox is little-endian, so multi-byte values are assembled byte by byte.
// That keeps this correct on any host, including big-endian ones.
std::uint16_t GuestMemory::read16(std::uint32_t address) const {
    requireCommitted(address, 2);
    const auto* b = reinterpret_cast<const unsigned char*>(base_ + address);
    return static_cast<std::uint16_t>(b[0] | (b[1] << 8));
}

std::uint32_t GuestMemory::read32(std::uint32_t address) const {
    requireCommitted(address, 4);
    const auto* b = reinterpret_cast<const unsigned char*>(base_ + address);
    return std::uint32_t(b[0]) | (std::uint32_t(b[1]) << 8) | (std::uint32_t(b[2]) << 16) |
           (std::uint32_t(b[3]) << 24);
}

void GuestMemory::write8(std::uint32_t address, std::uint8_t value) {
    requireCommitted(address, 1);
    base_[address] = std::byte(value);
}

void GuestMemory::write16(std::uint32_t address, std::uint16_t value) {
    requireCommitted(address, 2);
    auto* b = reinterpret_cast<unsigned char*>(base_ + address);
    b[0] = static_cast<unsigned char>(value);
    b[1] = static_cast<unsigned char>(value >> 8);
}

void GuestMemory::write32(std::uint32_t address, std::uint32_t value) {
    requireCommitted(address, 4);
    auto* b = reinterpret_cast<unsigned char*>(base_ + address);
    for (int i = 0; i < 4; ++i) {
        b[i] = static_cast<unsigned char>(value >> (8 * i));
    }
}

void GuestMemory::readBytes(std::uint32_t address, std::span<std::byte> destination) const {
    requireCommitted(address, static_cast<std::uint32_t>(destination.size()));
    std::memcpy(destination.data(), base_ + address, destination.size());
}

void GuestMemory::writeBytes(std::uint32_t address, std::span<const std::byte> source) {
    requireCommitted(address, static_cast<std::uint32_t>(source.size()));
    std::memcpy(base_ + address, source.data(), source.size());
}

void GuestMemory::fill(std::uint32_t address, std::uint32_t size, std::uint8_t value) {
    requireCommitted(address, size);
    std::memset(base_ + address, value, size);
}

} // namespace retricky::core
