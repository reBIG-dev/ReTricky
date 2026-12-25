// Picture files with BC7 blocks (see bc7.h), as DDS files: what HD texture
// packs come in, and what ReTricky keeps them in once they are imported.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace retricky::textures {

struct CompressedTexture {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    // Mip levels: the picture, and after it copies that are each half the size
    // of the one before.
    std::uint32_t levels = 1;
    // The blocks of all the levels, one level after another.
    std::vector<std::uint8_t> blocks;
};

// The width or height of a level: never less than 1.
std::uint32_t levelSide(std::uint32_t side, std::uint32_t level);

// Nothing if the file cannot be read, is damaged, or does not hold BC7 blocks.
// The files can come from anywhere, so nothing in them is trusted.
std::optional<CompressedTexture> readTextureFile(const std::filesystem::path& path);

// Returns whether the file was written whole.
bool writeTextureFile(const CompressedTexture& texture, const std::filesystem::path& path);

} // namespace retricky::textures
