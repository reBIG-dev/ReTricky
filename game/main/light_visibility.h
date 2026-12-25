// Remembers how much of each light with a glare (the sun, a flare or a lamp)
// is in view. See "Visibility tests" in docs/graphics/direct3d-replacement.md.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <vector>

// The game tests each light in every frame and asks for the result in the
// next. The window needs a few frames more to count the pixels, so the answer
// is that of an earlier test of the same light. The game's numbers do not say
// which light a test belongs to: they are given anew in each frame. So the
// tests are matched by where they are on the screen, as a light moves only a
// little from one frame to the next.
class LightVisibility {
  public:
    // Gives the pixels counted for a test, or -1 while they are not known.
    using Counted = std::function<std::int64_t(std::uint32_t test)>;

    // To be called once for each frame of the game.
    void startFrame();

    // The game has tested a light at this place on its screen, under its own
    // number for the test. test: a number of its own for each test.
    void tested(std::uint32_t gameNumber, std::uint32_t test, float x, float y);

    // The test under this number of the game's drew nothing on the screen.
    void testedOffScreen(std::uint32_t gameNumber);

    // How many pixels of the light tested under this number were in view when
    // last counted. A light that was never counted is taken as hidden: shown,
    // it would flash through what is in front of it.
    std::uint32_t pixelsInView(std::uint32_t gameNumber, const Counted& counted);

  private:
    struct Light {
        float x = 0; // Where it was tested last.
        float y = 0;
        float moveX = 0; // How far it moved in a frame.
        float moveY = 0;
        std::uint64_t frame = 0;            // When it was tested last.
        std::uint32_t pixels = 0;           // As counted last.
        std::vector<std::uint32_t> waiting; // Tests not counted yet, newest last.
    };
    struct Test {
        std::uint32_t gameNumber = 0;
        std::uint32_t number = 0;
        float x = 0;
        float y = 0;
    };

    void matchTests();
    void addTest(const std::shared_ptr<Light>& light, const Test& test);

    std::uint64_t frame_ = 1;
    std::vector<Test> newTests_; // Not matched with a light yet.
    std::vector<std::shared_ptr<Light>> lights_;
    std::map<std::uint32_t, std::shared_ptr<Light>> byGameNumber_;
};
