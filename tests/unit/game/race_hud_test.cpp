// Checks where the pieces of the race HUD go on a wide screen (race_hud.h).
// The places are ones the game really drew them at.

#include "race_hud.h"

#include "simple_test.h"

using race_hud::Piece;

namespace {

constexpr Piece kPlace = {45, 89, 49, 85, true};
constexpr Piece kTime = {54, 176, 420, 438, true};
constexpr Piece kScore = {451, 579, 45, 74, true};
constexpr Piece kTrickName = {242, 404, 422, 439, true};
constexpr Piece kTrickyMeter = {548, 552, 175, 408, false};

// The box with a trick's score, in the order the game draws it: the middle,
// the right end, the left end, and then its number.
std::vector<Piece> scoreBoxAt(float left, float top) {
    return {{left + 40, left + 194, top, top + 45, false},
            {left + 194, left + 233, top, top + 45, false},
            {left, left + 40, top, top + 45, false},
            {left + 50, left + 73, top + 15, top + 39, true},
            {left + 160, left + 195, top + 13, top + 37, true}};
}

void addTo(std::vector<Piece>& pieces, const std::vector<Piece>& more) {
    pieces.insert(pieces.end(), more.begin(), more.end());
}

void eachPieceGoesToItsOwnSide() {
    const std::vector<float> sides =
        race_hud::sidesFor({kPlace, kTime, kScore, kTrickName, kTrickyMeter});
    CHECK(sides == (std::vector<float>{-1, -1, 1, 0, 1}));
}

// The speed grows for a moment, so its unit reaches out of the left third.
void theUnitStaysBesideTheSpeed() {
    const std::vector<float> sides =
        race_hud::sidesFor({{49, 111, 386, 412, true}, {112, 220, 386, 419, true}});
    CHECK(sides == (std::vector<float>{-1, -1}));
}

void theScoreBoxStaysWholeAsItFlies() {
    float last = 0;
    for (float left = 200; left < 700; left += 10) {
        const std::vector<float> sides = race_hud::sidesFor(scoreBoxAt(left, 70));
        for (float side : sides) {
            CHECK_EQUAL(side, sides.front());
        }
        // It never jumps, nor goes back.
        CHECK(sides.front() >= last && sides.front() - last < 0.1f);
        last = sides.front();
    }
    CHECK_EQUAL(last, 1.0f);
}

// With another number on it, the game draws the ends first.
void theOrderOfTheBoxDoesNotMatter() {
    const std::vector<float> sides = race_hud::sidesFor({{252, 293, 69, 117, false},
                                                         {458, 499, 69, 117, false},
                                                         {293, 458, 69, 117, false},
                                                         {299, 333, 85, 111, true},
                                                         {422, 459, 85, 111, true}});
    for (float side : sides) {
        CHECK_EQUAL(side, sides.front());
    }
}

void theBoxDoesNotMoveTheRest() {
    std::vector<Piece> pieces = {kPlace, kTime, kScore, kTrickName, kTrickyMeter};
    addTo(pieces, scoreBoxAt(263, 69));
    const std::vector<float> sides = race_hud::sidesFor(pieces);
    CHECK_EQUAL(sides[0], -1.0f);
    CHECK_EQUAL(sides[1], -1.0f);
    CHECK_EQUAL(sides[2], 1.0f);
    CHECK_EQUAL(sides[3], 0.0f);
    CHECK_EQUAL(sides[4], 1.0f);
}

// The trick tutorial's controller and its buttons, some of which reach out of
// the left third.
void theButtonsStayOnTheController() {
    constexpr Piece kController = {55, 256, 34, 189, false};
    constexpr Piece kRightButton = {222, 242, 84, 104, false};
    constexpr Piece kRightStick = {180, 210, 150, 180, false};
    CHECK(race_hud::isController(kController));
    CHECK(!race_hud::isController(kTrickyMeter));
    const std::vector<float> sides = race_hud::sidesFor(
        {kController, kRightButton, kRightStick, kScore, kTrickName, kTrickyMeter});
    CHECK(sides == (std::vector<float>{-1, -1, -1, 1, 0, 1}));
}

void aNewBoxAndTheLastOneAreTwoBoxes() {
    std::vector<Piece> pieces = scoreBoxAt(203, 80); // In the middle.
    addTo(pieces, scoreBoxAt(330, 50));              // On its way.
    const std::vector<float> sides = race_hud::sidesFor(pieces);
    for (std::size_t i = 0; i < 5; ++i) {
        CHECK_EQUAL(sides[i], 0.0f);
        CHECK(sides[5 + i] > 0.5f);
        CHECK_EQUAL(sides[5 + i], sides[5]);
    }
}

} // namespace

int main() {
    RUN_TEST(eachPieceGoesToItsOwnSide);
    RUN_TEST(theUnitStaysBesideTheSpeed);
    RUN_TEST(theScoreBoxStaysWholeAsItFlies);
    RUN_TEST(theOrderOfTheBoxDoesNotMatter);
    RUN_TEST(theBoxDoesNotMoveTheRest);
    RUN_TEST(theButtonsStayOnTheController);
    RUN_TEST(aNewBoxAndTheLastOneAreTwoBoxes);
    return simple_test::finish();
}
