#include "retricky/textures/texture_file.h"

#include "retricky/textures/bc7.h"

#include <algorithm>
#include <array>
#include <bit>
#include <fstream>
#include <ios>

namespace retricky::textures {

namespace {

// A DDS file starts with 37 numbers of 4 bytes, little-endian. These are the
// places of those that matter here; the rest are 0.
enum HeaderNumber : std::size_t {
    kMagic = 0,
    kHeaderSize = 1,
    kFlags = 2,
    kHeight = 3,
    kWidth = 4,
    kTopLevelSize = 5,
    kLevelCount = 7,
    kPixelFormatSize = 19,
    kPixelFormatFlags = 20,
    kPixelFormatName = 21,
    kCapabilities = 27,
    kFormat = 32, // From here on: the longer header, which BC7 needs.
    kDimension = 33,
    kArraySize = 35,
    kNumbers = 37,
};
using Header = std::array<std::uint32_t, kNumbers>;

constexpr std::uint32_t kDdsMagic = 0x20534444;     // "DDS "
constexpr std::uint32_t kLongerHeader = 0x30315844; // "DX10"
constexpr std::uint32_t kBc7 = 98;
constexpr std::uint32_t kBc7Srgb = 99; // The same blocks.
constexpr std::uint32_t kTwoDimensions = 3;

// The largest picture that is read. No pack needs more, and a damaged file
// should not take all the memory there is.
constexpr std::uint32_t kLargestSide = 8192;

std::size_t sizeOfLevels(std::uint32_t width, std::uint32_t height, std::uint32_t levels) {
    std::size_t size = 0;
    for (std::uint32_t level = 0; level < levels; ++level) {
        size += compressedSize(levelSide(width, level), levelSide(height, level));
    }
    return size;
}

} // namespace

std::uint32_t levelSide(std::uint32_t side, std::uint32_t level) {
    return std::max(side >> level, 1u);
}

std::optional<CompressedTexture> readTextureFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::array<char, kNumbers * 4> bytes{};
    if (!file.read(bytes.data(), bytes.size())) {
        return std::nullopt;
    }

    Header header{};
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        header[i / 4] |= std::uint32_t{static_cast<std::uint8_t>(bytes[i])} << (8 * (i % 4));
    }

    if (header[kMagic] != kDdsMagic || header[kPixelFormatName] != kLongerHeader ||
        (header[kFormat] != kBc7 && header[kFormat] != kBc7Srgb) ||
        header[kDimension] != kTwoDimensions) {
        return std::nullopt;
    }

    CompressedTexture texture;
    texture.width = header[kWidth];
    texture.height = header[kHeight];
    texture.levels = std::max(header[kLevelCount], 1u);
    if (texture.width == 0 || texture.width > kLargestSide || texture.height == 0 ||
        texture.height > kLargestSide ||
        texture.levels >
            static_cast<std::uint32_t>(std::bit_width(std::max(texture.width, texture.height)))) {
        return std::nullopt;
    }

    texture.blocks.resize(sizeOfLevels(texture.width, texture.height, texture.levels));
    if (!file.read(reinterpret_cast<char*>(texture.blocks.data()),
                   static_cast<std::streamsize>(texture.blocks.size()))) {
        return std::nullopt;
    }

    return texture;
}

bool writeTextureFile(const CompressedTexture& texture, const std::filesystem::path& path) {
    Header header{};
    header[kMagic] = kDdsMagic;
    header[kHeaderSize] = 124;
    header[kFlags] = 0x000A1007; // Has a size, a format, mip levels and a data size.
    header[kHeight] = texture.height;
    header[kWidth] = texture.width;
    header[kTopLevelSize] =
        static_cast<std::uint32_t>(compressedSize(texture.width, texture.height));
    header[kLevelCount] = texture.levels;
    header[kPixelFormatSize] = 32;
    header[kPixelFormatFlags] = 0x4; // The format is given by name.
    header[kPixelFormatName] = kLongerHeader;
    header[kCapabilities] = 0x00401008; // A texture with mip levels.
    header[kFormat] = kBc7;
    header[kDimension] = kTwoDimensions;
    header[kArraySize] = 1;

    std::array<char, kNumbers * 4> bytes{};
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        bytes[i] = static_cast<char>((header[i / 4] >> (8 * (i % 4))) & 0xFF);
    }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(bytes.data(), bytes.size());
    file.write(reinterpret_cast<const char*>(texture.blocks.data()),
               static_cast<std::streamsize>(texture.blocks.size()));
    file.close();
    return !file.fail();
}

} // namespace retricky::textures
