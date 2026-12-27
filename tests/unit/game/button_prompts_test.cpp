// Checks how button prompts are spaced (button_prompts.h). The places are ones
// the game really drew them at.

#include "button_prompts.h"

#include "simple_test.h"

#include <cmath>
#include <cstddef>

using button_prompts::arrange;
using button_prompts::Change;
using button_prompts::Piece;
using Kind = button_prompts::Piece::Kind;

namespace {

constexpr Piece kR1 = {Kind::kShoulder, 304.9f, 316.6f, 420.3f, 426.6f};
constexpr Piece kPlus = {Kind::kLetters, 320.5f, 332, 420.3f, 429.3f};
constexpr Piece kPlusShadow = {Kind::kLetters, 322.3f, 333.8f, 422.1f, 431.1f};
constexpr Piece kSquare = {Kind::kButton, 336.2f, 353.8f, 417.9f, 435.5f};

bool near(float a, float b) {
    return std::abs(a - b) < 0.05f;
}

float shownMiddle(const Piece& piece, const Change& change) {
    return (piece.left + piece.right) / 2 + change.moveX;
}

float shownLeft(const Piece& piece, const Change& change) {
    return shownMiddle(piece, change) - (piece.right - piece.left) * change.zoom / 2;
}

float shownRight(const Piece& piece, const Change& change) {
    return shownMiddle(piece, change) + (piece.right - piece.left) * change.zoom / 2;
}

void anUberTrickIsSpacedEvenly() {
    const std::vector<Piece> pieces = {kPlusShadow, kPlus, kR1, kSquare};
    const std::vector<Change> changes = arrange(pieces);

    // R1 is wide, so it is not quite as high as Square.
    CHECK(near((kSquare.bottom - kSquare.top) * changes[3].zoom, 18));
    const float height = (kR1.bottom - kR1.top) * changes[2].zoom;
    CHECK(height > 14 && height < 18);

    // On one line.
    CHECK(near((kR1.top + kR1.bottom) / 2 + changes[2].moveY,
               (kSquare.top + kSquare.bottom) / 2 + changes[3].moveY));
    // The same gap on both sides of the plus.
    const float before = shownLeft(kPlus, changes[1]) - shownRight(kR1, changes[2]);
    const float after = shownLeft(kSquare, changes[3]) - shownRight(kPlus, changes[1]);
    CHECK(near(before, after));
    CHECK(before > 3);

    // The row keeps its middle, and the shadow stays with its letter.
    CHECK(near(shownLeft(kR1, changes[2]) + shownRight(kSquare, changes[3]),
               kR1.left + kSquare.right));
    CHECK(near(changes[0].moveX, changes[1].moveX));
}

void aLineOfTextKeepsItsLeftEnd() {
    const std::vector<Piece> pieces = {{Kind::kLetters, 175.7f, 307.9f, 262.9f, 277.9f},
                                       {Kind::kShoulder, 316.9f, 328.6f, 269.8f, 276.1f},
                                       {Kind::kLetters, 347.2f, 457.1f, 262.9f, 277.9f}};
    const std::vector<Change> changes = arrange(pieces);
    CHECK(near(changes[0].moveX, 0));
    CHECK(shownLeft(pieces[1], changes[1]) > pieces[0].right);
    CHECK(shownLeft(pieces[2], changes[2]) > shownRight(pieces[1], changes[1]));
}

// The list at the bottom right of the menus. The heights of the texts are those of
// their small letters.
void theButtonsOfAListAreInOneColumn() {
    const std::vector<Piece> pieces = {{Kind::kLetters, 523.2f, 566.6f, 386.4f, 394.4f},
                                       {Kind::kButton, 573.3f, 584.5f, 382.6f, 393.8f},
                                       {Kind::kLetters, 506.0f, 566.5f, 407.3f, 415.3f},
                                       {Kind::kButton, 573.9f, 585.1f, 403.5f, 414.7f},
                                       {Kind::kLetters, 516.0f, 567.4f, 428.2f, 436.2f},
                                       {Kind::kButton, 573.1f, 584.3f, 424.2f, 435.4f}};

    const std::vector<Change> changes = arrange(pieces);
    const float column = shownMiddle(pieces[1], changes[1]);
    for (const std::size_t text : {std::size_t{0}, std::size_t{2}, std::size_t{4}}) {
        const Piece& button = pieces[text + 1];
        const Change& change = changes[text + 1];
        CHECK(near(shownMiddle(button, change), column));
        CHECK(near((button.top + button.bottom) / 2 + change.moveY,
                   (pieces[text].top + pieces[text].bottom) / 2));
        CHECK(shownLeft(button, change) > pieces[text].right + 5);
        CHECK_EQUAL(change.zoom, 1.0f);
        CHECK_EQUAL(changes[text].moveX, 0.0f);
    }
}

void aButtonBeforeItsTextIsLevelWithIt() {
    // As in Options during a race. The Xbox's own buttons are lined up as well.
    for (const Kind kind : {Kind::kButton, Kind::kOther}) {
        const std::vector<Piece> pieces = {{kind, 65.5f, 83.1f, 379.1f, 390.7f},
                                           {Kind::kLetters, 91.4f, 119.9f, 384.8f, 392.8f}};
        const std::vector<Change> changes = arrange(pieces);
        CHECK(near((pieces[0].top + pieces[0].bottom) / 2 + changes[0].moveY, 388.8f));
        CHECK(near(shownRight(pieces[0], changes[0]) + 7, pieces[1].left));
    }
}

void eachAnswerHasItsButtonBeforeIt() {
    // "yes" and "no".
    const std::vector<Piece> pieces = {{Kind::kButton, 270, 282, 240, 252},
                                       {Kind::kLetters, 290, 316, 244, 252},
                                       {Kind::kButton, 324, 336, 240, 252},
                                       {Kind::kLetters, 342, 358, 244, 252}};
    const std::vector<Change> changes = arrange(pieces);
    CHECK(near(shownRight(pieces[0], changes[0]) + 7, pieces[1].left));
    CHECK(near(shownRight(pieces[2], changes[2]) + 7, pieces[3].left));
    CHECK_EQUAL(changes[1].moveX, 0.0f);
    CHECK_EQUAL(changes[3].moveX, 0.0f);
    CHECK(near(changes[0].moveY, 2));
    CHECK(near(changes[2].moveY, 2));
}

void theButtonsOfMenusAreFound() {
    using button_prompts::buttonsOfMenus;
    const std::vector<std::size_t> second = {1};
    const std::vector<std::size_t> none;

    // "select" with its button after it, in the menus outside a race.
    std::vector<Piece> pieces = {{Kind::kLetters, 187, 220, 382, 393},
                                 {Kind::kButton, 226, 244, 379, 397}};
    CHECK(buttonsOfMenus(pieces) == second);

    // The same in the tips before a race is "Then press Square".
    for (Piece& piece : pieces) {
        piece.inRace = true;
    }

    CHECK(buttonsOfMenus(pieces) == none);

    // "yes" and "no", over a race.
    pieces = {{Kind::kButton, 270, 282, 240, 252},
              {Kind::kLetters, 290, 316, 244, 252},
              {Kind::kButton, 324, 336, 240, 252},
              {Kind::kLetters, 342, 358, 244, 252}};
    for (Piece& piece : pieces) {
        piece.inRace = true;
    }

    CHECK(buttonsOfMenus(pieces) == (std::vector<std::size_t>{0, 2}));
}

void otherRowsStay() {
    // A button alone, and text far from a prompt.
    const std::vector<Piece> pieces = {{Kind::kLetters, 187.4f, 219.9f, 381.5f, 392.8f},
                                       {Kind::kButton, 65.5f, 83.1f, 379.1f, 396.7f},
                                       kR1,
                                       {Kind::kLetters, 268.9f, 374.6f, 384.9f, 401.6f}};
    const std::vector<Change> changes = arrange(pieces);
    for (const std::size_t i : {std::size_t{0}, std::size_t{1}, std::size_t{3}}) {
        CHECK_EQUAL(changes[i].zoom, 1.0f);
        CHECK_EQUAL(changes[i].moveX, 0.0f);
        CHECK_EQUAL(changes[i].moveY, 0.0f);
    }
    CHECK(near(changes[2].moveX, 0));
}

} // namespace

int main() {
    RUN_TEST(anUberTrickIsSpacedEvenly);
    RUN_TEST(aLineOfTextKeepsItsLeftEnd);
    RUN_TEST(theButtonsOfAListAreInOneColumn);
    RUN_TEST(aButtonBeforeItsTextIsLevelWithIt);
    RUN_TEST(eachAnswerHasItsButtonBeforeIt);
    RUN_TEST(theButtonsOfMenusAreFound);
    RUN_TEST(otherRowsStay);
    return simple_test::finish();
}
