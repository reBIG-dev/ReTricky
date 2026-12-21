// Turns an Xbox texture into plain RGBA pixels the host GPU can use.
//
// Xbox textures differ from PC ones in two ways:
//   - Most are "swizzled": pixels are stored in an interleaved order that suits
//     the Xbox's graphics chip, instead of row after row.
//   - The texture's header packs its format and size into one 32-bit word.
//
// A texture can have mip levels: smaller copies, each half the size of the
// one before, which the chip reads for parts of the scene far away so they do
// not shimmer. They follow the full-size picture in memory, one after another.
//
// Only what the game has been seen to use is supported so far; other formats
// decode to a visible magenta so they are easy to spot.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace xbox_texture {

// What the format word of a texture header says.
struct Description {
    std::uint32_t colourFormat = 0; // Xbox colour format number.
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    bool swizzled = false;
    bool compressed = false;         // DXT1, DXT3 or DXT5.
    std::uint32_t bytesPerPixel = 0; // 0 for compressed formats.
    std::uint32_t pitch = 0;         // Bytes per row of a linear texture.
    std::uint32_t levels = 1;        // Mip levels, the full-size picture included.

    // Bytes the top mip level takes in memory.
    std::uint32_t dataSize() const;

    // The same for mip level n (0 is the full-size picture): its width and
    // height halve at each level, down to 1.
    std::uint32_t levelWidth(std::uint32_t level) const;
    std::uint32_t levelHeight(std::uint32_t level) const;
    std::uint32_t levelSize(std::uint32_t level) const;

    // Where mip level n starts, in bytes from the start of the texture.
    std::uint32_t levelStart(std::uint32_t level) const;

    // Bytes all the mip levels take together.
    std::uint32_t allLevelsSize() const;
};

// Reads the Format and Size words of a texture header. Size is only used by
// linear (not swizzled) textures, whose size does not have to be a power of two.
// Returns false if the colour format is not supported yet.
bool describe(std::uint32_t formatWord, std::uint32_t sizeWord, Description& description);

// Decodes the top mip level into RGBA pixels, one 32-bit word each, laid out as
// bytes R, G, B, A (SDL_PIXELFORMAT_RGBA32).
std::vector<std::uint32_t> decode(const Description& description,
                                  std::span<const std::uint8_t> data);

// Decodes mip level n the same way. data is the whole texture, all its
// levels; a level that does not fit in it comes out magenta.
std::vector<std::uint32_t> decodeLevel(const Description& description,
                                       std::span<const std::uint8_t> data, std::uint32_t level);

} // namespace xbox_texture
