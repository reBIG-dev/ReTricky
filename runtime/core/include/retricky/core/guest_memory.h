// The Xbox's memory, as seen by the translated game code.
//
// The Xbox has a 32-bit address space. Translated code reaches Xbox ("guest")
// address A at host address hostBase() + A, so the whole 4 GiB range is
// reserved as one block when GuestMemory is created. Reserving costs no RAM:
// pages only use memory once they are committed, which the runtime does when
// it loads the game or the game allocates memory.
//
// Touching a page that was never committed crashes, like on the real console.
#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <vector>

namespace retricky::core {

class GuestMemoryError : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

class GuestMemory {
  public:
    static constexpr std::uint64_t kAddressSpaceSize = std::uint64_t(1) << 32;
    static constexpr std::uint32_t kPageSize = 4096;

    // Reserves the 4 GiB range. Throws GuestMemoryError if the host refuses.
    GuestMemory();
    ~GuestMemory();

    GuestMemory(const GuestMemory&) = delete;
    GuestMemory& operator=(const GuestMemory&) = delete;

    // Makes [address, address + size) usable, rounded out to whole pages.
    // New pages start filled with zeros; pages already committed keep their contents.
    void commit(std::uint32_t address, std::uint32_t size);

    // Gives the pages in [address, address + size) back to the host. Their
    // contents are lost and touching them crashes until they are committed again.
    void decommit(std::uint32_t address, std::uint32_t size);

    bool isCommitted(std::uint32_t address) const {
        return committedPages_[address / kPageSize] != 0;
    }

    // True if every page in [address, address + size) is committed. Drawing
    // asks this many thousands of times a frame, mostly about a few bytes in
    // one page, so that case is answered here.
    bool isRangeCommitted(std::uint32_t address, std::uint32_t size) const {
        if (address % kPageSize + std::uint64_t(size) <= kPageSize) {
            return size == 0 || committedPages_[address / kPageSize] != 0;
        }
        return arePagesCommitted(address, size);
    }

    // The host address of guest address 0. The translated code adds guest
    // addresses to this number (see g_xbox_mem_offset in the generated code).
    std::byte* hostBase() const {
        return base_;
    }

    std::byte* hostPointer(std::uint32_t address) const {
        return base_ + address;
    }

    // Reads and writes for runtime code. They check that the memory is committed
    // and throw GuestMemoryError if not, rather than crashing.
    std::uint8_t read8(std::uint32_t address) const;
    std::uint16_t read16(std::uint32_t address) const;
    std::uint32_t read32(std::uint32_t address) const {
        requireCommitted(address, 4);
        std::uint32_t value;
        std::memcpy(&value, base_ + address, sizeof(value));

        if constexpr (std::endian::native == std::endian::big) {
            // The Xbox is little-endian.
            value =
                (value >> 24) | ((value >> 8) & 0xFF00u) | ((value & 0xFF00u) << 8) | (value << 24);
        }

        return value;
    }

    void write8(std::uint32_t address, std::uint8_t value);
    void write16(std::uint32_t address, std::uint16_t value);
    void write32(std::uint32_t address, std::uint32_t value);
    void readBytes(std::uint32_t address, std::span<std::byte> destination) const;
    void writeBytes(std::uint32_t address, std::span<const std::byte> source);
    void fill(std::uint32_t address, std::uint32_t size, std::uint8_t value);

  private:
    bool arePagesCommitted(std::uint32_t address, std::uint32_t size) const;

    void requireCommitted(std::uint32_t address, std::uint32_t size) const {
        if (!isRangeCommitted(address, size)) {
            throwNotCommitted(address, size);
        }
    }
    [[noreturn]] static void throwNotCommitted(std::uint32_t address, std::uint32_t size);

    std::byte* base_ = nullptr;
    std::vector<std::uint8_t> committedPages_; // 1 for each committed 4 KiB page, else 0.
};

} // namespace retricky::core
