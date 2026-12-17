// The window the game is shown in.
//
// Direct3D's Clear and draw calls (replaced_direct3d.cpp) build up a frame
// here; Present hands it to the window. A frame holds triangles whose corners
// are already in screen coordinates, as the Xbox graphics chip would have
// worked them out (see docs/graphics/3d-drawing.md). frame_drawer.h says how
// they are drawn.
//
// The window has a thread of its own, opened by the first Clear, draw or
// Present. The game may draw from any of its threads: they hand finished frames
// to the window thread, which shows them and handles the window's events.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace game_window {

// A decoded texture: RGBA pixels, bytes R, G, B, A. A new TextureImage object
// is made whenever the game's texture changes; the window uploads each object
// to the GPU once.
struct TextureImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint32_t> pixels;
};

// One corner of a triangle, in the game's 640 x 480 screen coordinates.
struct Vertex {
    float x = 0;
    float y = 0;
    float z = 0;                       // Depth, 0 (near) to 1 (far).
    float rhw = 1;                     // 1 / w, for perspective-correct textures and colours.
    std::uint32_t colour = 0xFFFFFFFF; // 0xAARRGGBB, as Direct3D gives it.
    float u = 0;                       // Texture coordinates, 0 to 1.
    float v = 0;
};

// Fills the frame being drawn with a colour given as 0xAARRGGBB, removing
// everything drawn into it so far.
void clear(std::uint32_t argbColour);

// Clears the depth buffer of the frame being drawn, keeping the picture.
void clearDepth();

// Adds triangles (three vertices each) to the frame being drawn. texture may
// be null for untextured triangles. With useDepth, they are hidden behind
// what is nearer and hide what is further away.
void drawTriangles(std::shared_ptr<const TextureImage> texture, std::vector<Vertex> triangles,
                   bool useDepth = false);

// Adds a picture covering the whole screen to the frame being drawn, such as a
// video frame the game wrote straight into the screen image.
void drawFullScreen(std::shared_ptr<const TextureImage> picture);

// Hands the frame drawn since the last call to the window and waits until it is
// on screen, so the game runs at the screen's refresh rate as it did on the
// Xbox. Closing the window ends the program.
void present();

} // namespace game_window
