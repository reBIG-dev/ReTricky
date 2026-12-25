// Checks when a large picture is drawn in smaller parts because the graphics
// card is very slow (large_picture_check.h).

#include "large_picture_check.h"

#include "simple_test.h"

using game_window::LargePictureCheck;

namespace {

// Shows a hundred pictures. The card works these times on one in usual parts
// and on one in small parts.
void showPictures(LargePictureCheck& check, double usual, double small) {
    for (int picture = 0; picture < 100; ++picture) {
        const double working = check.wantsSmaller() ? small : usual;
        check.pictureShown(working, working);
    }
}

void keepsTheUsualPartsWhileTheCardIsFast() {
    LargePictureCheck check;
    showPictures(check, 6, 5);
    CHECK(!check.wantsSmaller());
    CHECK_EQUAL(check.mostPixels(), LargePictureCheck::kUsualPart);
}

void keepsSmallPartsIfTheyAreMuchFaster() {
    LargePictureCheck check;
    showPictures(check, 118, 5);
    CHECK(check.wantsSmaller());
    CHECK(check.smallerIsFaster());
    CHECK_EQUAL(check.mostPixels(), LargePictureCheck::kSmallPart);
}

void goesBackIfTheCardIsJustSlow() {
    LargePictureCheck check;
    showPictures(check, 40, 38);
    CHECK(!check.wantsSmaller());
}

// One picture now and then takes very long while something loads.
void singleLongStopsAreNotTheCard() {
    LargePictureCheck check;
    for (int picture = 0; picture < 500; ++picture) {
        const double working = picture % 7 == 0 ? 675 : 6;
        check.pictureShown(working, working);
        CHECK(!check.wantsSmaller());
    }
}

void looksAgainAfterAWhile() {
    LargePictureCheck check;
    showPictures(check, 40, 38);
    for (int second = 0; second < 40; ++second) {
        check.pictureShown(1000, 5);
    }
    showPictures(check, 118, 5);
    CHECK(check.smallerIsFaster());
}

} // namespace

int main() {
    RUN_TEST(keepsTheUsualPartsWhileTheCardIsFast);
    RUN_TEST(keepsSmallPartsIfTheyAreMuchFaster);
    RUN_TEST(goesBackIfTheCardIsJustSlow);
    RUN_TEST(singleLongStopsAreNotTheCard);
    RUN_TEST(looksAgainAfterAWhile);
    return simple_test::finish();
}
