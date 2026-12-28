// The game's texture banks (.xsh), as custom textures come in them: a list of pictures,
// each with its format and size before its pixels. All numbers are little-endian.
//
//   "SHPX", the file's size, the number of pictures, 4 letters
//   for each picture: its name in 4 letters, and where it starts
//   for each picture: its format (1 byte), 3 bytes, width and height (2 bytes each),
//                     8 bytes, and the pixels, row after row
#pragma once

#include "game_window.h"

#include <filesystem>
#include <memory>

namespace texture_bank {

// A picture of the bank, counted from 0, with smaller levels made from it down to one
// pixel. Its size is known at once; its pixels are read on another thread, which the
// window waits for (see TextureImage::decoded). Null if there is no such picture, or its
// format is not DXT1, DXT3, DXT5 or 32 bits a pixel.
std::shared_ptr<const game_window::TextureImage> readPicture(const std::filesystem::path& file,
                                                             int index);

// Adds the smaller levels, each half the width and height of the one before. Each number of a pixel
// is the average of four, on its own: in the riders' textures, the fourth is how much they shine.
void addSmallerLevels(game_window::TextureImage& image);

} // namespace texture_bank
