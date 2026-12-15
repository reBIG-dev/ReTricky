// The window the game is shown in.
//
// For now it shows only what the game clears the screen to: Direct3D's Clear
// fills the frame with a colour and Present puts it on screen. Drawing the
// game's models and textures comes next (see docs/graphics/direct3d-replacement.md).
//
// The window has a thread of its own, opened by the first Clear or Present. The
// game may draw from any of its threads: they hand finished frames to the
// window thread, which shows them and handles the window's events.
#pragma once

#include <cstdint>

namespace game_window {

// Fills the frame being drawn with a colour given as 0xAARRGGBB.
void clear(std::uint32_t argbColour);

// Hands the frame drawn since the last call to the window and waits until it is
// on screen, so the game runs at the screen's refresh rate as it did on the
// Xbox. Closing the window ends the program.
void present();

} // namespace game_window
