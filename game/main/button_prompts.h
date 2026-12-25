// Where the pieces of a button prompt go when the buttons have other shapes than
// the Xbox's.
//
// The game shows which buttons to press as a row of loose pieces: a picture for
// each button and the letters between them, as in "R1 + Square" for an uber
// trick, a trick of the trick book, or a line of text in the tips. It leaves as
// much room as the Xbox's buttons need. Those of other controllers are wider or
// flatter, so ReTricky shows the buttons of a row equally large and spaces the row
// anew, by the shape of each picture.
//
// The menus show a line of text with one button beside it, as in "select" or
// "back". There the game draws the button a little too high, and not quite below
// the one above. ReTricky puts it level with the letters, always as far from them,
// and the buttons of a list below each other. That goes for the Xbox's as well.
#pragma once

#include <cstddef>
#include <vector>

namespace button_prompts {

// One piece, where it is seen on the game's own 640 x 480 screen: without the empty
// border that a button's picture has. The height of text is that of its small letters,
// such as e and n: a tall letter or one that reaches below the line does not count.
struct Piece {
    enum class Kind {
        kOther,    // A button not to show larger: an arrow, a stick, or the Xbox's own.
        kLetters,  // Text.
        kButton,   // A button such as Square.
        kShoulder, // A shoulder button, such as L1 or L2.
    };
    Kind kind = Kind::kOther;
    float left = 0;
    float right = 0;
    float top = 0;
    float bottom = 0;
    bool inRace = false; // Part of the race's HUD, or of a menu over the race.
};

// What to do with a piece: show it this much larger, from its middle, and move
// it this far to the right and down.
struct Change {
    float zoom = 1;
    float moveX = 0;
    float moveY = 0;
};

// The pieces that show which button to press in a menu, as beside "select" or "back".
// The others belong to a trick, or to a sentence such as "Then press Square".
std::vector<std::size_t> buttonsOfMenus(const std::vector<Piece>& pieces);

// The change for each piece. Pieces that are not part of a prompt stay as they are.
std::vector<Change> arrange(const std::vector<Piece>& pieces);

} // namespace button_prompts
