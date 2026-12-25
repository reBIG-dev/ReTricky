// Checks when the render scale is lowered to keep the frame rate steady
// (steady_frame_rate.h).

#include "steady_frame_rate.h"

#include "simple_test.h"

using game_window::SteadyFrameRate;

namespace {

constexpr double kWanted = 1000.0 / 60;

// Shows two seconds of pictures that take the given time each, of which the
// graphics card works the given time.
void showPictures(SteadyFrameRate& steady, double each, double working) {
    for (double time = 0; time < 2000; time += each) {
        steady.pictureShown(each, working, kWanted);
    }
}

void staysAtTheChosenScaleWhileTheCardKeepsUp() {
    SteadyFrameRate steady(200);
    showPictures(steady, kWanted, 16.0);
    CHECK_EQUAL(steady.scale(), 200);
}

void goesDownWhenTheCardIsTooSlow() {
    SteadyFrameRate steady(200);
    bool changed = false;
    for (int picture = 0; picture < 20 && !changed; ++picture) {
        changed = steady.pictureShown(kWanted * 2, kWanted * 2, kWanted);
    }
    CHECK(changed);
    CHECK_EQUAL(steady.scale(), 140); // Half the pixels: 141%, in steps of 5.
}

void staysWhenSomethingElseIsTooSlow() {
    SteadyFrameRate steady(200);
    showPictures(steady, kWanted * 2, 5.0); // The processor is late, not the card.
    CHECK_EQUAL(steady.scale(), 200);
}

void hasALowestScale() {
    SteadyFrameRate steady(200);
    showPictures(steady, kWanted * 10, kWanted * 10);
    showPictures(steady, kWanted * 10, kWanted * 10);
    CHECK_EQUAL(steady.scale(), SteadyFrameRate::kLowestScale);
    SteadyFrameRate small(50); // The player's own choice is never raised.
    showPictures(small, kWanted * 10, kWanted * 10);
    CHECK_EQUAL(small.scale(), 50);
}

void goesUpAfterLoading() {
    SteadyFrameRate steady(200);
    for (int picture = 0; picture < 20; ++picture) {
        steady.pictureShown(kWanted * 2, kWanted * 2, kWanted);
    }
    CHECK_EQUAL(steady.scale(), 140);
    CHECK(steady.pictureShown(3000, 0, kWanted));
    CHECK_EQUAL(steady.scale(), 175);
    CHECK(steady.pictureShown(3000, 0, kWanted));
    CHECK_EQUAL(steady.scale(), 200); // Never above the chosen scale.
    CHECK(!steady.pictureShown(3000, 0, kWanted));
}

// The card is too slow until the scale has gone down once.
void goDown(SteadyFrameRate& steady) {
    while (steady.scale() == steady.chosenScale()) {
        steady.pictureShown(kWanted * 2, kWanted * 2, kWanted);
    }
}

void goesUpWhenThereIsRoom() {
    SteadyFrameRate steady(200);
    goDown(steady);
    CHECK_EQUAL(steady.scale(), 140);
    showPictures(steady, kWanted, 4.0);
    CHECK_EQUAL(steady.scale(), 140); // Not at once.
    for (int i = 0; i < 6; ++i) {
        showPictures(steady, kWanted, 4.0);
    }
    CHECK_EQUAL(steady.scale(), 200);
}

void staysWhenThereIsLittleRoom() {
    SteadyFrameRate steady(200);
    goDown(steady);
    for (int i = 0; i < 20; ++i) {
        showPictures(steady, kWanted, 10.0);
    }
    CHECK_EQUAL(steady.scale(), 140);
}

void waitsLongerAfterGoingUpWasAMistake() {
    SteadyFrameRate steady(200);
    goDown(steady);
    while (steady.scale() == 140) {
        showPictures(steady, kWanted, 4.0);
    }
    while (steady.scale() > 140) {
        steady.pictureShown(kWanted * 2, kWanted * 2, kWanted);
    }
    const int scale = steady.scale();
    for (int i = 0; i < 6; ++i) { // Twelve seconds: enough the first time.
        showPictures(steady, kWanted, 4.0);
    }
    CHECK_EQUAL(steady.scale(), scale);
}

} // namespace

int main() {
    RUN_TEST(staysAtTheChosenScaleWhileTheCardKeepsUp);
    RUN_TEST(goesDownWhenTheCardIsTooSlow);
    RUN_TEST(staysWhenSomethingElseIsTooSlow);
    RUN_TEST(hasALowestScale);
    RUN_TEST(goesUpAfterLoading);
    RUN_TEST(goesUpWhenThereIsRoom);
    RUN_TEST(staysWhenThereIsLittleRoom);
    RUN_TEST(waitsLongerAfterGoingUpWasAMistake);
    return simple_test::finish();
}
