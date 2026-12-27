#include "retricky/kernel/address_allocator.h"

#include <algorithm>

namespace retricky::kernel {

namespace {

std::uint64_t alignUp(std::uint64_t value, std::uint32_t alignment) {
    return (value + alignment - 1) & ~std::uint64_t(alignment - 1);
}

} // namespace

std::optional<std::uint32_t> AddressAllocator::allocate(std::uint32_t size, std::uint32_t alignment,
                                                        std::uint32_t lowest,
                                                        std::uint32_t highest) {
    if (size == 0 || alignment == 0) {
        return std::nullopt;
    }
    const std::uint64_t limit = std::min<std::uint64_t>(end_, std::uint64_t(highest) + 1);
    std::uint64_t candidate = alignUp(std::max(start_, lowest), alignment);

    // Walk the used ranges in address order, trying the gap before each one.
    for (const auto& [usedStart, usedSize] : used_) {
        if (candidate + size <= usedStart) {
            break;
        }
        candidate = std::max(candidate, alignUp(std::uint64_t(usedStart) + usedSize, alignment));
    }
    if (candidate + size > limit) {
        return std::nullopt;
    }
    used_[static_cast<std::uint32_t>(candidate)] = size;
    return static_cast<std::uint32_t>(candidate);
}

bool AddressAllocator::claim(std::uint32_t address, std::uint32_t size) {
    const std::uint64_t end = std::uint64_t(address) + size;
    if (size == 0 || address < start_ || end > end_) {
        return false;
    }

    // The first used range ending after address must start at or after end.
    auto next = used_.lower_bound(address);
    if (next != used_.begin()) {
        auto previous = std::prev(next);
        if (std::uint64_t(previous->first) + previous->second > address) {
            return false;
        }
    }

    if (next != used_.end() && next->first < end) {
        return false;
    }

    used_[address] = size;
    return true;
}

std::uint32_t AddressAllocator::free(std::uint32_t address) {
    const auto found = used_.find(address);
    if (found == used_.end()) {
        return 0;
    }
    const std::uint32_t size = found->second;
    used_.erase(found);
    return size;
}

std::optional<std::pair<std::uint32_t, std::uint32_t>>
AddressAllocator::rangeContaining(std::uint32_t address) const {
    auto next = used_.upper_bound(address);
    if (next == used_.begin()) {
        return std::nullopt;
    }
    const auto& [start, size] = *std::prev(next);
    if (address - start < size) {
        return std::make_pair(start, size);
    }
    return std::nullopt;
}

} // namespace retricky::kernel
