// How the list of custom maps on Select Venue looks: a dark band across the screen with
// the maps' titles, the one that is marked in gold, and an arrow at each end of a slider
// beside them.
#pragma once

#include "game_pictures.h"
#include "game_window.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace custom_map_list {

constexpr int kRows = 6; // The most titles shown at once.

// The number of the first map shown, so that the marked one is among them. before: the
// first one shown until now.
int firstShown(int before, int marked, int count);

// Two triangles for each letter of a line of text, on the game's 640 x 480 screen.
struct Line {
    float middle = 320; // Of the line.
    float top = 0;
    float letterSize = 1; // Of the size they have in the font.
    std::uint32_t colour = 0xFFFFFFFF;
};
std::vector<game_window::Vertex> layOut(const game_pictures::Font& font, std::string_view text,
                                        const Line& line);

struct Pictures {
    std::shared_ptr<const game_window::TextureImage> arrow; // Points up.
    std::shared_ptr<const game_window::TextureImage> track;
    std::shared_ptr<const game_window::TextureImage> slider;
    std::shared_ptr<const game_window::TextureImage> letters;
};

struct View {
    std::vector<std::string> titles; // Of every map.
    int first = 0;                   // The first one shown.
    int marked = 0;
    float letterSize = 1;
    float zoom = 1; // How much larger the menus are shown, from the middle of the screen.
};

// Adds the list to the frame being drawn.
void draw(const View& view, const game_pictures::Font& font, const Pictures& pictures);

} // namespace custom_map_list
