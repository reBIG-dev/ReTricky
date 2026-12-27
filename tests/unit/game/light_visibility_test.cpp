// Checks that the glare of the sun, flares and lamps never flashes because a
// count of its visible pixels comes late (light_visibility.h).

#include "light_visibility.h"

#include <map>

#include "simple_test.h"

namespace {

// Stands in for the window: counts the pixels of each test some frames late.
struct Window {
    std::map<std::uint32_t, std::int64_t> pixels;
    std::uint32_t lastCounted = 0;

    LightVisibility::Counted counted() {
        return [this](std::uint32_t test) {
            return test <= lastCounted && pixels.contains(test) ? pixels[test] : -1;
        };
    }
};

void aLightIsHiddenUntilItIsCounted() {
    LightVisibility lights;
    Window window;
    window.pixels = {{1, 256}};
    lights.tested(0, 1, 300, 50);
    lights.startFrame();
    CHECK_EQUAL(lights.pixelsInView(0, window.counted()), 0u);
    window.lastCounted = 1;
    CHECK_EQUAL(lights.pixelsInView(0, window.counted()), 256u);
}

// The sun stays behind a mountain while the window is behind by more frames
// at some times than at others.
void aHiddenLightNeverFlashesWhenCountsAreLate() {
    LightVisibility lights;
    Window window;
    for (std::uint32_t frame = 1; frame <= 200; ++frame) {
        const std::uint32_t late = frame % 40 < 20 ? 3 : 15;
        window.pixels[frame] = 0;
        window.lastCounted = frame > late ? frame - late : 0;
        CHECK_EQUAL(lights.pixelsInView((frame - 1) % 2, window.counted()), 0u);
        lights.tested(frame % 2, frame, 300 + static_cast<float>(frame), 50);
        lights.startFrame();
    }
}

void theLastCountStaysWhileTheWindowIsBehind() {
    LightVisibility lights;
    Window window;
    for (std::uint32_t frame = 1; frame <= 50; ++frame) {
        window.pixels[frame] = 200;
        window.lastCounted = frame < 10 ? frame : 10; // Nothing is counted any more.
        lights.tested(0, frame, 300, 50);
        lights.startFrame();
        CHECK_EQUAL(lights.pixelsInView(0, window.counted()), 200u);
    }
}

// The game numbers its tests anew in each frame, so a light's number changes
// when another one comes into view.
void lightsAreNotMixedUpWhenTheirNumbersChange() {
    LightVisibility lights;
    Window window;

    std::uint32_t test = 0;
    for (std::uint32_t frame = 1; frame <= 60; ++frame) {
        const bool lampInView = frame % 7 < 4;
        std::uint32_t number = 0;
        if (lampInView) {
            window.pixels[++test] = 128;
            lights.tested(number++, test, 100, 200);
        }

        window.pixels[++test] = 0;
        lights.tested(number, test, 400 + static_cast<float>(frame) * 2, 40);
        lights.startFrame();
        window.lastCounted = test > 6 ? test - 6 : 0;
        CHECK_EQUAL(lights.pixelsInView(number, window.counted()), 0u);
    }
}

// Turning the camera moves the sun quickly over the screen.
void aLightIsFollowedWhileTheCameraTurns() {
    LightVisibility lights;
    Window window;

    float x = 0;
    float speed = 0;
    for (std::uint32_t frame = 1; frame <= 12; ++frame) {
        window.pixels[frame] = 256;
        window.lastCounted = frame > 2 ? frame - 2 : 0;
        speed += 9;
        x += speed;
        lights.tested(0, frame, x, 50);
        lights.startFrame();

        if (frame > 2) {
            CHECK_EQUAL(lights.pixelsInView(0, window.counted()), 256u);
        }
    }
}

void aLightOffTheScreenIsNotInView() {
    LightVisibility lights;
    Window window;
    window.pixels = {{1, 256}};
    window.lastCounted = 1;
    lights.tested(0, 1, 300, 50);
    lights.startFrame();
    lights.testedOffScreen(0);
    lights.startFrame();
    CHECK_EQUAL(lights.pixelsInView(0, window.counted()), 0u);
}

} // namespace

int main() {
    RUN_TEST(aLightIsHiddenUntilItIsCounted);
    RUN_TEST(aHiddenLightNeverFlashesWhenCountsAreLate);
    RUN_TEST(theLastCountStaysWhileTheWindowIsBehind);
    RUN_TEST(lightsAreNotMixedUpWhenTheirNumbersChange);
    RUN_TEST(aLightIsFollowedWhileTheCameraTurns);
    RUN_TEST(aLightOffTheScreenIsNotInView);
    return simple_test::finish();
}
