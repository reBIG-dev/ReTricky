// Reads JPEG pictures, which SDL cannot. For the pictures of YouTube videos on the
// Community screen.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace retricky::launcher {

struct JpegPicture {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels; // Red, green and blue of each, row by row.
};

// Nothing if it is not a JPEG, is damaged, or is of a kind this does not read: only
// baseline ones with 8 bits per colour, in grey or in colour, up to 4096 pixels wide and
// high. YouTube's are.
std::optional<JpegPicture> readJpeg(const std::vector<std::uint8_t>& file);

} // namespace retricky::launcher
