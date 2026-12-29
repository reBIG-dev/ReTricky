#include "bar_colours.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace retricky::launcher {

namespace {

struct Rgb {
    float red = 0; // Each from 0 to 1.
    float green = 0;
    float blue = 0;
};

Rgb fromHue(float hue, float saturation, float brightness) {
    // How much of the colour's strongest part each of the three has.
    auto part = [&](float offset) {
        const float place = std::fmod(offset + hue / 60, 6.0f);
        const float missing = std::clamp(std::min(place, 4 - place), 0.0f, 1.0f);
        return brightness * (1 - saturation * missing);
    };
    return {part(5), part(3), part(1)};
}

float hueOf(const Rgb& colour, float highest, float range) {
    float hue = 0;
    if (highest == colour.red) {
        hue = 60 * (colour.green - colour.blue) / range;
    } else if (highest == colour.green) {
        hue = 60 * (colour.blue - colour.red) / range + 120;
    } else {
        hue = 60 * (colour.red - colour.green) / range + 240;
    }
    return hue < 0 ? hue + 360 : hue;
}

// How light a colour looks, from 0 to 1. Blue looks much darker than yellow.
float lightness(const Rgb& colour) {
    return 0.21f * colour.red + 0.72f * colour.green + 0.07f * colour.blue;
}

// As it is written in RCSS, such as "#1f2a40ff".
std::string text(const Rgb& colour, int alpha = 255) {
    auto whole = [](float part) { return static_cast<unsigned>(std::lround(part * 255)); };
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "#%02x%02x%02x%02x", whole(colour.red),
                  whole(colour.green), whole(colour.blue), static_cast<unsigned>(alpha));
    return buffer;
}

// The lightest colours of the wheel are yellow, cyan and magenta. How far the
// nearest of them is from this hue, in degrees; below 0 the other way round.
float toLightestHue(float hue) {
    return 60 - std::fmod(hue, 120.0f);
}

} // namespace

MainColour mainColourOf(SDL_Surface* picture) {
    // A small copy is enough, and quick to go through.
    constexpr int kSize = 64;
    SDL_Surface* small = SDL_ScaleSurface(picture, kSize, kSize, SDL_SCALEMODE_LINEAR);
    if (small == nullptr) {
        return {};
    }

    // The colour wheel in 24 parts: how much of the picture is in each.
    constexpr int kParts = 24;
    std::array<float, kParts> amount = {};
    float saturations = 0;
    float weights = 0;
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize / 2; ++x) {
            Rgb pixel;
            SDL_ReadSurfacePixelFloat(small, x, y, &pixel.red, &pixel.green, &pixel.blue, nullptr);

            const float highest = std::max({pixel.red, pixel.green, pixel.blue});
            const float range = highest - std::min({pixel.red, pixel.green, pixel.blue});
            if (range <= 0) {
                weights += highest;
                continue;
            }

            const int part = static_cast<int>(hueOf(pixel, highest, range) / 360 * kParts);
            amount[static_cast<std::size_t>(part % kParts)] += range;
            saturations += range; // The saturation times how bright the pixel is.
            weights += highest;
        }
    }

    SDL_DestroySurface(small);
    if (weights <= 0 || saturations <= 0) {
        return {};
    }

    // The fullest part, and the middle of it and its two neighbours.
    const auto fullest =
        static_cast<int>(std::max_element(amount.begin(), amount.end()) - amount.begin());
    float sum = 0;
    float places = 0;
    for (int step = -1; step <= 1; ++step) {
        const float here = amount[static_cast<std::size_t>((fullest + step + kParts) % kParts)];
        sum += here;
        places += here * static_cast<float>(step);
    }
    const float place = static_cast<float>(fullest) + 0.5f + places / sum;
    const float hue = std::fmod(place * 360 / kParts + 360, 360.0f);
    return {hue, saturations / weights};
}

std::string matchingStyle(const MainColour& colour) {
    // A grey picture gets a grey bar; anything with some colour a clear tint.
    const float strength = std::min(1.0f, colour.saturation * 1.6f);
    auto shade = [&](float saturation, float brightness) {
        return fromHue(colour.hue, saturation * strength, brightness);
    };
    const std::string left = text(shade(0.62f, 0.27f));
    const std::string right = text(shade(0.62f, 0.17f));

    // Paler until it stands out from the bar, which blue only does when paler.
    float saturation = 0.82f;
    while (lightness(shade(saturation, 1)) < 0.55f && saturation > 0) {
        saturation -= 0.02f;
    }
    const Rgb bright = shade(saturation, 1);

    // The frame's light end is nearer to the lightest hue, its deep end further away.
    const float lighter = std::clamp(toLightestHue(colour.hue), -18.0f, 18.0f);
    const std::string frameTop = text(fromHue(colour.hue + lighter + 360, 0.85f * strength, 1));
    const std::string frameBottom =
        text(fromHue(colour.hue - lighter / 3 + 360, 0.95f * strength, 0.95f));

    const Rgb inside = shade(0.35f, 0.12f);

    return "#top-bar { decorator: horizontal-gradient(" + left + " " + right + "); }\n" +
           ".nav-tab.chosen { color: " + text(bright) + "; decorator: vertical-gradient(" +
           text(bright, 8) + " " + text(bright, 80) + "); }\n" +
           ".nav-tab.chosen img { image-color: " + text(bright) + "; }\n" +
           ".link { background-color: " + text(shade(0.6f, 0.09f), 176) + "; }\n" +
           ".link:hover { background-color: " + text(shade(0.6f, 0.36f)) +
           "; border-color: " + text(bright) + "; }\n" +
           ".nav-tab.focused, .link.focused, .community-card:hover { border-color: " +
           text(bright) + "; }\n" + "#news { decorator: vertical-gradient(" + frameTop + " " +
           frameBottom + "); }\n" + "#news-inside { background-color: " + text(inside) + "; }\n" +
           "#news-fade { decorator: vertical-gradient(" + text(inside, 0) + " " + text(inside) +
           "); }\n" +
           "#news-date, .news-heading, .bullet, .community-heading { color: " + text(bright) +
           "; }\n" + "#news-more.focused, .news-section.focused { border-color: " + text(bright) +
           "; }\n";
}

} // namespace retricky::launcher
