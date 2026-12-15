// Hands out ranges of guest addresses, for the kernel's memory functions.
//
// It only keeps track of which addresses are in use; committing the memory
// itself is up to the caller (see GuestMemory).
#pragma once

#include <cstdint>
#include <map>
#include <optional>

namespace retricky::kernel {

class AddressAllocator {
  public:
    // Manages the addresses [start, end).
    AddressAllocator(std::uint32_t start, std::uint32_t end) : start_(start), end_(end) {}

    // Finds the lowest free range of size bytes that starts at a multiple of
    // alignment (a power of two) and lies within [lowest, highest]. Returns its
    // start, or nothing if there is no such range.
    std::optional<std::uint32_t> allocate(std::uint32_t size, std::uint32_t alignment,
                                          std::uint32_t lowest = 0,
                                          std::uint32_t highest = UINT32_MAX);

    // Marks a specific range as used, if it is free. Returns false if any of it is taken.
    bool claim(std::uint32_t address, std::uint32_t size);

    // Frees the range that starts at address. Returns its size, or 0 if no
    // range starts there.
    std::uint32_t free(std::uint32_t address);

    // The range containing address, as {start, size}, if any.
    std::optional<std::pair<std::uint32_t, std::uint32_t>>
    rangeContaining(std::uint32_t address) const;

  private:
    std::uint32_t start_;
    std::uint32_t end_;
    std::map<std::uint32_t, std::uint32_t> used_; // start -> size
};

} // namespace retricky::kernel
