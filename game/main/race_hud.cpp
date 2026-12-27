// See race_hud.h.

#include "race_hud.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace race_hud {

namespace {

constexpr float kThird = 640.0f / 3;

// The box with a trick's score is drawn above this line, as three pictures
// side by side: its left end, its middle and its right end.
constexpr float kLowestBox = 135.0f;

// The box flies from the middle of the screen to the score at the right. By
// the time its own middle is here, it has gone all the way with the score.
constexpr float kFlightStart = 330.0f;
constexpr float kFlightEnd = 540.0f;

struct Box {
    Piece extent;
    std::array<std::size_t, 3> pictures; // Their numbers in the list of pieces.
};

float middleOf(const Piece& piece) {
    return (piece.left + piece.right) / 2;
}

// True if the second of two pictures starts where the first one ends, in the
// same row.
bool endsAt(const Piece& first, const Piece& second) {
    constexpr float kTolerance = 1.5f;
    return std::abs(first.top - second.top) <= kTolerance &&
           std::abs(first.bottom - second.bottom) <= kTolerance &&
           std::abs(first.right - second.left) <= kTolerance;
}

// The game draws the three pictures of a box in any order, and two boxes can
// be on the screen at once.
std::vector<Box> boxesIn(const std::vector<Piece>& pieces) {
    std::vector<std::size_t> pictures;
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        if (!pieces[i].letters && pieces[i].bottom <= kLowestBox) {
            pictures.push_back(i);
        }
    }

    std::vector<Box> boxes;
    for (std::size_t middle : pictures) {
        const auto left = std::ranges::find_if(
            pictures, [&](std::size_t other) { return endsAt(pieces[other], pieces[middle]); });
        const auto right = std::ranges::find_if(
            pictures, [&](std::size_t other) { return endsAt(pieces[middle], pieces[other]); });
        if (left != pictures.end() && right != pictures.end()) {
            Box box{pieces[middle], {*left, middle, *right}};
            box.extent.left = pieces[*left].left;
            box.extent.right = pieces[*right].right;
            boxes.push_back(box);
        }
    }

    return boxes;
}

// The side for a box, changing smoothly as it flies.
float sideOfBox(const Box& box) {
    const float way = (middleOf(box.extent) - kFlightStart) / (kFlightEnd - kFlightStart);
    const float t = std::clamp(way, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

float heightOfMiddle(const Piece& piece) {
    return (piece.top + piece.bottom) / 2;
}

bool isInside(const Piece& piece, const Piece& box) {
    const float x = middleOf(piece);
    const float y = heightOfMiddle(piece);
    return x >= box.left && x <= box.right && y >= box.top && y <= box.bottom;
}

// The box that some letters are written in, or null. A new box can appear
// before the last one has flown away; the letters are in the middle of
// theirs.
const Box* boxAround(const Piece& letters, const std::vector<Box>& boxes) {
    const Box* nearest = nullptr;
    float distance = 0;
    for (const Box& box : boxes) {
        const float off = std::abs(heightOfMiddle(letters) - heightOfMiddle(box.extent));
        if (isInside(letters, box.extent) && (nearest == nullptr || off < distance)) {
            nearest = &box;
            distance = off;
        }
    }
    return nearest;
}

// The side for a piece on its own: the third of the screen it lies in. Below
// the top, a piece that reaches out of the outer thirds is a part of the text
// in the middle, unless it starts where the speed and the time do: they grow
// for a moment when they change.
float sideOfPiece(const Piece& piece) {
    constexpr float kOuterColumn = 120.0f; // The unit of the speed starts at 112.
    const float middle = middleOf(piece);
    const bool atTheTop = piece.bottom <= kLowestBox;

    // Along the top the middle of a piece counts, as the score grows towards
    // the middle of the screen.
    if (middle <= kThird) {
        const bool onTheLeft = atTheTop || piece.right <= kThird || piece.left <= kOuterColumn;
        return onTheLeft ? -1.0f : 0.0f;
    }

    if (middle >= 2 * kThird) {
        const bool onTheRight =
            atTheTop || piece.left >= 2 * kThird || piece.right >= 640.0f - kOuterColumn;
        return onTheRight ? 1.0f : 0.0f;
    }

    return 0;
}

} // namespace

bool isController(const Piece& piece) {
    // It is 201 wide and 155 high. The menus' panels and the box with a trick's
    // score are wider or lower.
    const float width = piece.right - piece.left;
    const float height = piece.bottom - piece.top;
    return !piece.letters && width >= 180 && width <= 230 && height >= 140 && height <= 170 &&
           middleOf(piece) <= kThird;
}

bool liesOn(const Piece& piece, const Piece& controller) {
    return isInside(piece, controller);
}

std::vector<float> sidesFor(const std::vector<Piece>& pieces) {
    const std::vector<Box> boxes = boxesIn(pieces);
    const auto controller = std::ranges::find_if(pieces, isController);
    std::vector<float> sides;
    sides.reserve(pieces.size());

    for (const Piece& piece : pieces) {
        if (controller != pieces.end() && liesOn(piece, *controller)) {
            sides.push_back(sideOfPiece(*controller));
            continue;
        }

        const Box* box = piece.letters ? boxAround(piece, boxes) : nullptr;
        sides.push_back(box != nullptr ? sideOfBox(*box) : sideOfPiece(piece));
    }

    for (const Box& box : boxes) {
        for (std::size_t picture : box.pictures) {
            sides[picture] = sideOfBox(box);
        }
    }

    return sides;
}

} // namespace race_hud
