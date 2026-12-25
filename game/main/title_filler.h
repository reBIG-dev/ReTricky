// Artwork around the title screen's picture, for wide screens.
//
// The title picture is on a pair of doors in front of the lounge, which slide
// apart when the game starts. The Xbox only ever showed the 4:3 middle, so
// everything beside and above the doors is black. ReTricky fills it with
// paint splatter, brush strokes and dots in the picture's own colours, that
// belong to the doors and move with them (see "Around the title picture" in
// docs/graphics/3d-drawing.md).
//
// The artwork is worked out here, while the game runs, so there is no
// picture file. The large SSX on the left is read from the title picture in
// the player's own copy of the game.
//
// A picture file can take the place of all of it, the title picture included
// (see title_picture.h). It belongs to the doors in the same way.
#pragma once

#include "game_window.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>

namespace title_filler {

// Starts painting the artwork, from the title picture in the game's files, so
// that it is ready before the title screen shows. Call before the game starts,
// once the settings are in place. If the picture is not found there, the
// artwork is painted when the title screen first shows instead.
void prepare(const std::filesystem::path& gameData);

// Saves a PNG file to start a title picture from: the player's own title
// picture, enlarged, with ReTricky's artwork around it, in the size and shape
// title_picture reads. It holds artwork from the game's disc, so it is only for
// the player. Returns whether it was saved; the log says why not.
bool saveTemplate(const std::filesystem::path& gameData, const std::filesystem::path& file);

// The four textures the title picture is made of, each 256 x 256.
enum Panel { kTopLeft, kBottomLeft, kTopRight, kBottomRight, kPanels };

// The panel whose texture has these contents, by its hash (see
// content_hash.h).
std::optional<Panel> panelWithHash(std::uint64_t contentHash);

// Where a panel's corner is: its place in the texture (u, v), and on the
// game's screen as the vertex program gave it (x and y in pixels, the depth,
// and the distance from the camera, w).
struct Corner {
    float u = 0;
    float v = 0;
    float x = 0;
    float y = 0;
    float depth = 0;
    float w = 1;
};

// Call when the game draws one of the panels. Nothing is drawn yet.
void panelDrawn(Panel panel, const std::shared_ptr<const game_window::TextureImage>& image,
                std::span<const Corner> corners);

// Draws the artwork around the panels drawn since the last startFrame, or the
// title picture's file over them, if there were any. Call once the frame's solid
// 3D objects are drawn.
void drawAroundDoors();

// Call at the start of every frame.
void startFrame();

} // namespace title_filler
