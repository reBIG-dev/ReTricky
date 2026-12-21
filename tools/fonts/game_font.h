// Reading the game's fonts and turning them into TrueType files.
//
// SSX Tricky keeps its fonts in data/fonts/*.ffn ("FNTF" files): a list of
// letters and one picture holding them all, 4 bits per pixel. A TrueType
// file made from one draws each pixel as a small square, so the letters keep
// the game's blocky look at any size. The launcher's settings font,
// assets/fonts/menu-font.ttf, was made this way from menu.ffn.
//
// The FNTF layout (little-endian):
//   0x00  "FNTF"
//   0x0A  16 bits: number of letters
//   0x14  32 bits: where the letter list starts
//   0x1C  32 bits: where the picture starts
//   Each letter, 12 bytes: character (16 bits), width, height, x and y in the
//   picture (16 bits each), advance, left bearing, top (from the top of the
//   line), one unused byte.
//   The picture: 16 bytes of header with its width and height (16 bits each)
//   at +4 and +6, then the pixels, two per byte, the left one in the high 4
//   bits.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace retricky::fonts {

struct BitmapLetter {
    char32_t character = 0;
    int width = 0;
    int height = 0;
    int advance = 0; // Pixels to the next letter.
    int left = 0;    // Pixels from the pen to the letter's left edge.
    int top = 0;     // Pixels from the top of the line to the letter's top.
    // How strongly each pixel is drawn, 0 to 15, row by row from the top.
    std::vector<std::uint8_t> pixels;
};

struct BitmapFont {
    std::vector<BitmapLetter> letters;
};

// Reads an FNTF font file. Nothing if the file is missing or not one.
std::optional<BitmapFont> readGameFont(const std::filesystem::path& path);

// Reads an FNTF font from the file's bytes.
std::optional<BitmapFont> gameFontFromBytes(const std::vector<std::uint8_t>& bytes);

// Makes a TrueType font file of the bitmap font: every pixel drawn at least
// half strength becomes a square. The font's size (its em) is the height of
// its line, from the top of the capitals' line to the lowest letter's bottom
// (16 pixels for the game's menu font).
std::vector<std::uint8_t> trueTypeFromBitmapFont(const BitmapFont& font,
                                                 const std::string& familyName);

} // namespace retricky::fonts
