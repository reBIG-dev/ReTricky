// Turns an Xbox texture into plain RGBA pixels the host GPU can use.
//
// Xbox textures differ from PC ones in two ways:
//   - Most are "swizzled": pixels are stored in an interleaved order that suits
//     the Xbox's graphics chip, instead of row after row.
//   - The texture's header packs its format and size into one 32-bit word.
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

    // Bytes the top mip level takes in memory.
    std::uint32_t dataSize() const;
};

// Reads the Format and Size words of a texture header. Size is only used by
// linear (not swizzled) textures, whose size does not have to be a power of two.
// Returns false if the colour format is not supported yet.
bool describe(std::uint32_t formatWord, std::uint32_t sizeWord, Description& description);

// Decodes the top mip level into RGBA pixels, one 32-bit word each, laid out as
// bytes R, G, B, A (SDL_PIXELFORMAT_RGBA32).
std::vector<std::uint32_t> decode(const Description& description,
                                  std::span<const std::uint8_t> data);

} // namespace xbox_texture
