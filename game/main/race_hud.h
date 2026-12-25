// Where the pieces of the race HUD go on a wide screen.
//
// The game draws its HUD for a 4:3 screen, as many loose pieces: a letter, a
// line of text, one end of a box. On a wider screen (--hud-aspect) the speed
// and the time move left, the score and the Tricky meter move right, and the
// trick names stay in the middle. What belongs together must move together,
// so this looks at all the pieces of a frame at once.
#pragma once

#include <vector>

namespace race_hud {

// One piece, where the game draws it on its own 640 x 480 screen.
struct Piece {
    float left = 0;
    float right = 0;
    float top = 0;
    float bottom = 0;
    bool letters = false; // Text, or else a picture.
};

// True for the picture of a controller that the trick tutorial shows at the top
// left. It is as wide as some menu panels.
bool isController(const Piece& piece);

// True if the middle of a piece, such as a lit button, is on that picture.
bool liesOn(const Piece& piece, const Piece& controller);

// For each piece, the side of the screen it goes with: -1 is the left, 0 the
// middle and 1 the right. The box with the score for a trick appears in the
// middle and then flies to the right, so its pieces are in between for a
// moment.
std::vector<float> sidesFor(const std::vector<Piece>& pieces);

} // namespace race_hud
