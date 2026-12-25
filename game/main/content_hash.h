// The hash ReTricky knows the contents of a texture by.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

inline std::uint64_t hashOfContents(std::span<const std::uint8_t> bytes) {
    std::uint64_t hash = 0xCBF29CE484222325ull; // FNV-1a, 8 bytes at a time.
    std::size_t position = 0;
    for (; position + 8 <= bytes.size(); position += 8) {
        std::uint64_t word;
        std::memcpy(&word, bytes.data() + position, sizeof(word));
        hash = (hash ^ word) * 0x100000001B3ull;
    }
    for (; position < bytes.size(); ++position) {
        hash = (hash ^ bytes[position]) * 0x100000001B3ull;
    }
    return hash;
}
