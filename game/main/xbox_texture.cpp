#include "xbox_texture.h"

#include <algorithm>
#include <bit>

namespace xbox_texture {

namespace {

// Xbox colour format numbers (bits 8-15 of the format word).
enum ColourFormat : std::uint32_t {
    kA1R5G5B5 = 0x02,
    kX1R5G5B5 = 0x03,
    kA4R4G4B4 = 0x04,
    kR5G6B5 = 0x05,
    kA8R8G8B8 = 0x06,
    kX8R8G8B8 = 0x07,
    kDxt1 = 0x0C,
    kDxt3 = 0x0E,
    kDxt5 = 0x0F,
    kLinearA1R5G5B5 = 0x10,
    kLinearR5G6B5 = 0x11,
    kLinearA8R8G8B8 = 0x12,
    kA8 = 0x19,
    kLinearX8R8G8B8 = 0x1E,
    kLinearA4R4G4B4 = 0x1D,
};

constexpr std::uint32_t kMagenta = 0xFFFF00FF; // As bytes R, G, B, A.

std::uint32_t rgba(std::uint32_t r, std::uint32_t g, std::uint32_t b, std::uint32_t a) {
    return r | (g << 8) | (b << 16) | (a << 24);
}

// Widens an n-bit colour channel to 8 bits.
std::uint32_t expand(std::uint32_t value, int bits) {
    return (value * 255 + ((1u << bits) - 1) / 2) / ((1u << bits) - 1);
}

std::uint32_t convertPixel(std::uint32_t format, std::uint32_t value) {
    switch (format) {
    case kA8R8G8B8:
    case kLinearA8R8G8B8:
        return rgba((value >> 16) & 0xFF, (value >> 8) & 0xFF, value & 0xFF, value >> 24);
    case kX8R8G8B8:
    case kLinearX8R8G8B8:
        return rgba((value >> 16) & 0xFF, (value >> 8) & 0xFF, value & 0xFF, 0xFF);
    case kA4R4G4B4:
    case kLinearA4R4G4B4:
        return rgba(expand((value >> 8) & 0xF, 4), expand((value >> 4) & 0xF, 4),
                    expand(value & 0xF, 4), expand((value >> 12) & 0xF, 4));
    case kA1R5G5B5:
    case kLinearA1R5G5B5:
        return rgba(expand((value >> 10) & 0x1F, 5), expand((value >> 5) & 0x1F, 5),
                    expand(value & 0x1F, 5), (value & 0x8000) ? 0xFF : 0);
    case kX1R5G5B5:
        return rgba(expand((value >> 10) & 0x1F, 5), expand((value >> 5) & 0x1F, 5),
                    expand(value & 0x1F, 5), 0xFF);
    case kR5G6B5:
    case kLinearR5G6B5:
        return rgba(expand((value >> 11) & 0x1F, 5), expand((value >> 5) & 0x3F, 6),
                    expand(value & 0x1F, 5), 0xFF);
    case kA8:
        return rgba(0xFF, 0xFF, 0xFF, value & 0xFF);
    default:
        return kMagenta;
    }
}

// Where pixel (x, y) is stored in a swizzled texture, counted in pixels. The
// bits of x and y are interleaved (x in the even bits, y in the odd bits) for
// as long as both have bits left; the rest of the longer side follows on top.
std::uint32_t swizzledIndex(std::uint32_t x, std::uint32_t y, std::uint32_t width,
                            std::uint32_t height) {
    std::uint32_t index = 0;
    std::uint32_t bit = 0;
    for (std::uint32_t mask = 1; mask < width || mask < height; mask <<= 1) {
        if (mask < width) {
            index |= ((x & mask) != 0 ? 1u : 0u) << bit++;
        }
        if (mask < height) {
            index |= ((y & mask) != 0 ? 1u : 0u) << bit++;
        }
    }
    return index;
}

std::uint32_t readLittleEndian(std::span<const std::uint8_t> data, std::size_t offset,
                               std::uint32_t bytes) {
    std::uint32_t value = 0;
    for (std::uint32_t i = 0; i < bytes; ++i) {
        value |= static_cast<std::uint32_t>(data[offset + i]) << (8 * i);
    }
    return value;
}

std::uint32_t colour565(std::uint32_t value) {
    return rgba(expand((value >> 11) & 0x1F, 5), expand((value >> 5) & 0x3F, 6),
                expand(value & 0x1F, 5), 0xFF);
}

std::uint32_t channel(std::uint32_t colour, int shift) {
    return (colour >> shift) & 0xFF;
}

std::uint32_t mix(std::uint32_t a, std::uint32_t b, std::uint32_t weightA, std::uint32_t weightB,
                  std::uint32_t total) {
    return rgba((channel(a, 0) * weightA + channel(b, 0) * weightB) / total,
                (channel(a, 8) * weightA + channel(b, 8) * weightB) / total,
                (channel(a, 16) * weightA + channel(b, 16) * weightB) / total, 0xFF);
}

// Decodes DXT1/3/5 ("S3TC") compressed data: 4x4 pixel blocks of 8 or 16 bytes.
void decodeCompressed(const Description& description, std::span<const std::uint8_t> data,
                      std::vector<std::uint32_t>& pixels) {
    const bool hasAlphaBlock = description.colourFormat != kDxt1;
    const std::uint32_t blockBytes = hasAlphaBlock ? 16 : 8;
    const std::uint32_t blocksWide = std::max(1u, description.width / 4);
    const std::uint32_t blocksHigh = std::max(1u, description.height / 4);

    for (std::uint32_t blockY = 0; blockY < blocksHigh; ++blockY) {
        for (std::uint32_t blockX = 0; blockX < blocksWide; ++blockX) {
            const std::size_t block = (blockY * blocksWide + blockX) * blockBytes;
            const std::size_t colourBlock = block + (hasAlphaBlock ? 8 : 0);

            const std::uint32_t c0 = readLittleEndian(data, colourBlock, 2);
            const std::uint32_t c1 = readLittleEndian(data, colourBlock + 2, 2);
            std::uint32_t palette[4] = {colour565(c0), colour565(c1), 0, 0};
            if (c0 > c1 || hasAlphaBlock) {
                palette[2] = mix(palette[0], palette[1], 2, 1, 3);
                palette[3] = mix(palette[0], palette[1], 1, 2, 3);
            } else {
                palette[2] = mix(palette[0], palette[1], 1, 1, 2);
                palette[3] = 0; // Transparent black.
            }
            const std::uint32_t indices = readLittleEndian(data, colourBlock + 4, 4);

            // DXT5 alpha: two end values and 3-bit indices.
            std::uint32_t alphaValues[8] = {};
            std::uint64_t alphaIndices = 0;
            if (description.colourFormat == kDxt5) {
                const std::uint32_t a0 = data[block];
                const std::uint32_t a1 = data[block + 1];
                alphaValues[0] = a0;
                alphaValues[1] = a1;

                for (std::uint32_t i = 2; i < 8; ++i) {
                    if (a0 > a1) {
                        alphaValues[i] = (a0 * (8 - i) + a1 * (i - 1)) / 7;
                    } else if (i < 6) {
                        alphaValues[i] = (a0 * (6 - i) + a1 * (i - 1)) / 5;
                    } else {
                        alphaValues[i] = (i == 6) ? 0 : 255;
                    }
                }

                for (std::uint32_t i = 0; i < 6; ++i) {
                    alphaIndices |= static_cast<std::uint64_t>(data[block + 2 + i]) << (8 * i);
                }
            }

            for (std::uint32_t py = 0; py < 4; ++py) {
                for (std::uint32_t px = 0; px < 4; ++px) {
                    const std::uint32_t x = blockX * 4 + px;
                    const std::uint32_t y = blockY * 4 + py;
                    if (x >= description.width || y >= description.height) {
                        continue;
                    }

                    const std::uint32_t pixel = py * 4 + px;
                    std::uint32_t colour = palette[(indices >> (2 * pixel)) & 3];
                    if (description.colourFormat == kDxt3) {
                        const std::uint32_t alpha4 =
                            (data[block + pixel / 2] >> (4 * (pixel % 2))) & 0xF;
                        colour = (colour & 0x00FFFFFF) | (expand(alpha4, 4) << 24);
                    } else if (description.colourFormat == kDxt5) {
                        const auto alphaIndex =
                            static_cast<std::uint32_t>((alphaIndices >> (3 * pixel)) & 7);
                        colour = (colour & 0x00FFFFFF) | (alphaValues[alphaIndex] << 24);
                    }

                    pixels[y * description.width + x] = colour;
                }
            }
        }
    }
}

} // namespace

std::uint32_t Description::dataSize() const {
    return levelSize(0);
}

std::uint32_t Description::levelWidth(std::uint32_t level) const {
    return std::max(1u, width >> level);
}

std::uint32_t Description::levelHeight(std::uint32_t level) const {
    return std::max(1u, height >> level);
}

std::uint32_t Description::levelSize(std::uint32_t level) const {
    const std::uint32_t levelWide = levelWidth(level);
    const std::uint32_t levelHigh = levelHeight(level);
    if (compressed) {
        // Whole 4 x 4 blocks, even for levels smaller than a block.
        const std::uint32_t blockBytes = colourFormat == kDxt1 ? 8 : 16;
        return std::max(1u, levelWide / 4) * std::max(1u, levelHigh / 4) * blockBytes;
    }
    if (!swizzled && pitch != 0) {
        return pitch * levelHigh;
    }
    return levelWide * levelHigh * bytesPerPixel;
}

std::uint32_t Description::levelStart(std::uint32_t level) const {
    std::uint32_t start = 0;
    for (std::uint32_t before = 0; before < level; ++before) {
        start += levelSize(before);
    }
    return start;
}

std::uint32_t Description::allLevelsSize() const {
    return levelStart(levels);
}

bool describe(std::uint32_t formatWord, std::uint32_t sizeWord, Description& description) {
    description = {};
    description.colourFormat = (formatWord >> 8) & 0xFF;

    switch (description.colourFormat) {
    case kA8R8G8B8:
    case kX8R8G8B8:
        description.bytesPerPixel = 4;
        description.swizzled = true;
        break;
    case kA1R5G5B5:
    case kX1R5G5B5:
    case kA4R4G4B4:
    case kR5G6B5:
        description.bytesPerPixel = 2;
        description.swizzled = true;
        break;
    case kA8:
        description.bytesPerPixel = 1;
        description.swizzled = true;
        break;
    case kLinearA8R8G8B8:
    case kLinearX8R8G8B8:
        description.bytesPerPixel = 4;
        break;
    case kLinearA1R5G5B5:
    case kLinearR5G6B5:
    case kLinearA4R4G4B4:
        description.bytesPerPixel = 2;
        break;
    case kDxt1:
    case kDxt3:
    case kDxt5:
        description.compressed = true;
        break;
    default:
        return false;
    }

    if (sizeWord != 0) {
        // Linear textures (never mip mapped): width and height minus one, in
        // bits 0-11 and 12-23.
        description.width = (sizeWord & 0xFFF) + 1;
        description.height = ((sizeWord >> 12) & 0xFFF) + 1;

        // Bytes per row, in units of 64, minus one, in bits 24-31.
        description.pitch = (((sizeWord >> 24) & 0xFF) + 1) * 64;
    } else {
        // Power-of-two textures: log2 of width and height in bits 20-23 and 24-27.
        description.width = 1u << ((formatWord >> 20) & 0xF);
        description.height = 1u << ((formatWord >> 24) & 0xF);

        // The number of mip levels, in bits 16-19. A level smaller than 1
        // pixel each way cannot exist, whatever the word says.
        const auto mostLevels = static_cast<std::uint32_t>(
            std::bit_width(std::max(description.width, description.height)));
        description.levels = std::clamp((formatWord >> 16) & 0xF, 1u, mostLevels);
    }

    return true;
}

std::vector<std::uint32_t> decodeLevel(const Description& description,
                                       std::span<const std::uint8_t> data, std::uint32_t level) {
    // A mip level is decoded as a texture of its own size, starting where it
    // starts.
    Description levelDescription = description;
    levelDescription.width = description.levelWidth(level);
    levelDescription.height = description.levelHeight(level);
    levelDescription.levels = 1;
    const std::size_t start = description.levelStart(level);
    if (level >= description.levels || start > data.size()) {
        return std::vector<std::uint32_t>(
            static_cast<std::size_t>(levelDescription.width) * levelDescription.height, kMagenta);
    }
    return decode(levelDescription, data.subspan(start));
}

std::vector<std::uint32_t> decode(const Description& description,
                                  std::span<const std::uint8_t> data) {
    std::vector<std::uint32_t> pixels(
        static_cast<std::size_t>(description.width) * description.height, kMagenta);
    if (data.size() < description.dataSize()) {
        return pixels;
    }

    if (description.compressed) {
        decodeCompressed(description, data, pixels);
        return pixels;
    }

    // Where each column and each row starts, in bytes. In a swizzled texture
    // the bits of x and y never overlap, so a pixel's place is its column's
    // and its row's added together: worked out once per column and row
    // instead of once per pixel.
    const std::uint32_t width = description.width;

    const std::uint32_t height = description.height;
    const std::uint32_t bytes = description.bytesPerPixel;
    std::vector<std::size_t> columnStart(width);
    std::vector<std::size_t> rowStart(height);
    if (description.swizzled) {
        for (std::uint32_t x = 0; x < width; ++x) {
            columnStart[x] = static_cast<std::size_t>(swizzledIndex(x, 0, width, height)) * bytes;
        }

        for (std::uint32_t y = 0; y < height; ++y) {
            rowStart[y] = static_cast<std::size_t>(swizzledIndex(0, y, width, height)) * bytes;
        }
    } else {
        const std::uint32_t pitch = description.pitch != 0 ? description.pitch : width * bytes;

        for (std::uint32_t x = 0; x < width; ++x) {
            columnStart[x] = static_cast<std::size_t>(x) * bytes;
        }

        for (std::uint32_t y = 0; y < height; ++y) {
            rowStart[y] = static_cast<std::size_t>(y) * pitch;
        }
    }

    for (std::uint32_t y = 0; y < height; ++y) {
        std::uint32_t* row = pixels.data() + static_cast<std::size_t>(y) * width;
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::size_t offset = rowStart[y] + columnStart[x];
            row[x] = convertPixel(description.colourFormat, readLittleEndian(data, offset, bytes));
        }
    }
    return pixels;
}

} // namespace xbox_texture
