#include "picture_pace.h"

#include "simple_test.h"

#include <cmath>

using game_window::PicturePace;
using Seconds = PicturePace::Seconds;

namespace {

constexpr Seconds kStep{1.0 / 60};

bool isNear(float value, float expected) {
    return std::abs(value - expected) < 0.01f;
}

} // namespace

void aPictureHalfwayBetweenTwoFramesIsHalfWay() {
    PicturePace pace;
    PicturePace::Time at{Seconds(100)};
    for (int frame = 0; frame < 10; ++frame) {
        at += kStep;
        pace.frameArrived(at, at);
    }
    CHECK(isNear(pace.progressAt(at), 0.0f));
    CHECK(isNear(pace.progressAt(at + kStep / 2), 0.5f));
    CHECK(isNear(pace.progressAt(at + kStep), 1.0f));
}

void aLateFrameLeavesThePictureAtTheOneBefore() {
    PicturePace pace;
    const PicturePace::Time at{Seconds(100)};
    pace.frameArrived(at, at);
    CHECK_EQUAL(pace.progressAt(at + kStep * 3), 1.0f);
}

// Frames that come a little early and a little late by turns must not make
// the movement start and stop.
void smallDifferencesInTimeAreEvenedOut() {
    PicturePace pace;
    PicturePace::Time at{Seconds(100)};
    for (int frame = 0; frame < 50; ++frame) {
        at += kStep;
        const Seconds off(frame % 2 == 0 ? 0.001 : -0.001);
        pace.frameArrived(at + off, at + off);
    }
    CHECK(std::abs(pace.progressAt(at + kStep / 2) - 0.5f) < 0.06f);
}

// At 40 frames a second the way from one to the next takes 1/40 second.
void slowFramesMakeTheWayLonger() {
    PicturePace pace;
    PicturePace::Time at{Seconds(100)};
    const Seconds slowFrame(1.0 / 40);
    for (int frame = 0; frame < 50; ++frame) {
        at += slowFrame;
        pace.frameArrived(at, at);
    }
    CHECK(isNear(pace.progressAt(at + slowFrame / 2), 0.5f));
}

// The way starts when the slowest of the last frames would have been ready.
void theWorkDoesNotChangeThePace() {
    PicturePace pace;
    PicturePace::Time at{Seconds(100)};
    for (int frame = 0; frame < 50; ++frame) {
        at += kStep;
        const Seconds work(frame % 2 == 0 ? 0.008 : 0.003);
        pace.frameArrived(at, at + work);
    }
    CHECK(isNear(pace.progressAt(at + Seconds(0.008)), 0.0f));
    CHECK(isNear(pace.progressAt(at + Seconds(0.008) + kStep / 2), 0.5f));
}

void afterLoadingItStartsAfresh() {
    PicturePace pace;
    PicturePace::Time at{Seconds(100)};
    pace.frameArrived(at, at);
    at += Seconds(5);
    pace.frameArrived(at, at);
    CHECK(isNear(pace.progressAt(at), 0.0f));
    CHECK(isNear(pace.progressAt(at + kStep / 2), 0.5f));
}

int main() {
    RUN_TEST(aPictureHalfwayBetweenTwoFramesIsHalfWay);
    RUN_TEST(aLateFrameLeavesThePictureAtTheOneBefore);
    RUN_TEST(smallDifferencesInTimeAreEvenedOut);
    RUN_TEST(slowFramesMakeTheWayLonger);
    RUN_TEST(theWorkDoesNotChangeThePace);
    RUN_TEST(afterLoadingItStartsAfresh);
    return simple_test::finish();
}
