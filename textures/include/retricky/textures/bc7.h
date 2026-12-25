// BC7, a way to store pictures that graphics cards read as they are.
//
// A picture is cut into blocks of 4 x 4 pixels, and each takes 16 bytes: a
// quarter of what plain pixels take, both on the disk and in the graphics
// card's memory. Khronos describes the format in its Data Format Specification.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace retricky::textures {

inline constexpr std::uint32_t kBlockSide = 4; // In pixels.
inline constexpr std::uint32_t kBlockBytes = 16;

using Block = std::array<std::uint8_t, kBlockBytes>;
// A block's pixels, row by row. Each is 4 bytes: red, green, blue and alpha.
using BlockPixels = std::array<std::uint32_t, kBlockSide * kBlockSide>;

BlockPixels decodeBlock(const Block& block);

// Always uses the format's mode 6: every pixel of the block lies on one line
// between two colours. That is quick, and close enough for pictures that have
// been enlarged, whose colours change little within a block.
Block encodeBlock(const BlockPixels& pixels);

// The bytes a picture takes. Sides that are not a multiple of 4 are rounded up.
std::size_t compressedSize(std::uint32_t width, std::uint32_t height);

// Whole pictures. The pixels go row by row, and blocks must hold
// compressedSize bytes.
std::vector<std::uint32_t> decode(std::span<const std::uint8_t> blocks, std::uint32_t width,
                                  std::uint32_t height);
std::vector<std::uint8_t> encode(std::span<const std::uint32_t> pixels, std::uint32_t width,
                                 std::uint32_t height);

} // namespace retricky::textures
