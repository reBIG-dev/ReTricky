// How the list that R3 opens in a menu looks (r3_menu.h): a dark band across the screen
// with the titles of the mods, the one that is marked in gold, an arrow at each end of a
// slider beside them, and notes about the marked one below them.
#pragma once

#include "game_pictures.h"
#include "game_window.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace menu_list {

constexpr int kMostRows = 6; // Titles shown at once.

// The number of the first title shown, so that the marked one is among them. before: the
// first one shown until now.
int firstShown(int before, int marked, int count, int rows = kMostRows);

// Two triangles for each letter of a line of text, on the game's 640 x 480 screen.
struct Line {
    float middle = 320; // Of the line.
    float top = 0;
    float letterSize = 1; // Of the size they have in the font.
    std::uint32_t colour = 0xFFFFFFFF;
};
std::vector<game_window::Vertex> layOut(const game_pictures::Font& font, std::string_view text,
                                        const Line& line);

// How wide a text is at the font's own size.
float widthOf(const game_pictures::Font& font, std::string_view text);

// A line of the notes, as it fits beside the slider.
struct NoteLine {
    std::string text;
    float letterSize = 1;
    float top = 0;
};
// The notes from the band's bottom up. One that is too wide is made smaller, then broken
// in two at a space, then in three, and only then cut short at its end. letterSize: that of the
// titles.
std::vector<NoteLine> layOutNotes(const game_pictures::Font& font,
                                  const std::vector<std::string>& notes, float letterSize);

// How many titles there is room for above these notes, up to most.
int rowsAbove(const std::vector<NoteLine>& notes, int most);

struct Pictures {
    std::shared_ptr<const game_window::TextureImage> arrow; // Points up.
    std::shared_ptr<const game_window::TextureImage> track;
    std::shared_ptr<const game_window::TextureImage> slider;
    std::shared_ptr<const game_window::TextureImage> letters;
};

struct View {
    std::vector<std::string> titles; // All of them, in the characters of the game's letters.
    std::vector<std::string> notes;  // About the marked one. Can be empty.
    int first = 0;                   // The first title shown until now.
    int marked = 0;
    int mostRows = kMostRows;
    float middle = 320; // Of the titles.
    float letterSize = 1;
    float zoom = 1; // How much larger the menus are shown, from the middle of the screen.
};

// Adds the list to the frame being drawn. Returns the first title shown.
int draw(const View& view, const game_pictures::Font& font, const Pictures& pictures);

} // namespace menu_list
