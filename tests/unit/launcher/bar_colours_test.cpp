#include "bar_colours.h"

#include "simple_test.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <string>

using namespace retricky::launcher;

// The main colour of a picture whose left and right halves are filled.
MainColour colourOf(SDL_Color left, SDL_Color right) {
    SDL_Surface* picture = SDL_CreateSurface(200, 100, SDL_PIXELFORMAT_RGBA32);
    const SDL_Rect leftHalf = {0, 0, 100, 100};
    const SDL_Rect rightHalf = {100, 0, 100, 100};
    SDL_FillSurfaceRect(picture, &leftHalf,
                        SDL_MapSurfaceRGBA(picture, left.r, left.g, left.b, 255));
    SDL_FillSurfaceRect(picture, &rightHalf,
                        SDL_MapSurfaceRGBA(picture, right.r, right.g, right.b, 255));
    const MainColour colour = mainColourOf(picture);
    SDL_DestroySurface(picture);
    return colour;
}

void findsTheColourOnTheLeft() {
    const SDL_Color orange = {255, 128, 0, 255};
    const SDL_Color blue = {0, 128, 255, 255};
    CHECK(std::fabs(colourOf(orange, blue).hue - 30) < 9);
    CHECK(std::fabs(colourOf(blue, orange).hue - 210) < 9);
    CHECK(colourOf(blue, orange).saturation > 0.9f);
}

void greyHasNoColour() {
    const SDL_Color grey = {90, 90, 90, 255};
    CHECK(colourOf(grey, grey).saturation < 0.05f);
    CHECK(colourOf({0, 0, 0, 255}, {0, 0, 0, 255}).saturation < 0.05f);
}

void theStyleHasTheColour() {
    CHECK(matchingStyle({120, 1}) != matchingStyle({210, 1}));
    // Grey: the chosen tab is white.
    CHECK(matchingStyle({0, 0}).find(".nav-tab.chosen { color: #ffffffff;") != std::string::npos);
}

// The two colours of the What's New box's frame, as "#rrggbbaa #rrggbbaa".
std::string frameColours(const MainColour& colour) {
    const std::string style = matchingStyle(colour);
    const std::string start = "#news { decorator: vertical-gradient(";
    const std::size_t place = style.find(start);
    return place == std::string::npos ? "" : style.substr(place + start.size(), 19);
}

void theFrameFollowsTheBackground() {
    const std::string orange = frameColours({28, 1});
    const std::string blue = frameColours({210, 1});
    // Yellow to orange: all of the red, less green at the bottom, hardly any blue.
    CHECK_EQUAL(orange.substr(1, 2), "ff");
    CHECK(orange.substr(3, 2) > orange.substr(13, 2));
    CHECK(orange.substr(5, 2) < "40");
    // Light to deep blue.
    CHECK_EQUAL(blue.substr(5, 2), "ff");
    CHECK(blue.substr(3, 2) > blue.substr(13, 2));
    CHECK(blue.substr(1, 2) < "40");
}

int main() {
    RUN_TEST(findsTheColourOnTheLeft);
    RUN_TEST(greyHasNoColour);
    RUN_TEST(theStyleHasTheColour);
    RUN_TEST(theFrameFollowsTheBackground);
    return simple_test::finish();
}
