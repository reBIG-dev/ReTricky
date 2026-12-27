// See title_filler.h.

#include "title_filler.h"

#include "content_hash.h"
#include "game_archive.h"
#include "texture_decoder.h"
#include "title_picture.h"
#include "xbox_texture.h"

#include "retricky/core/log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace title_filler {

namespace {

// ---- Coordinates ----

// The doors' own coordinates, in about the size of the game's pixels on the
// title screen: (0, 0) is the top left corner of the closed doors.
constexpr float kDoorsWidth = 794.0f;
constexpr float kDoorsHeight = 400.0f;
constexpr float kMiddle = kDoorsWidth / 2; // Where the doors meet.

// The part of the doors' plane that a 32:9 screen shows with the game's own
// field of view, and some more for the doors' lean: this far out to the side
// of the doors, and this far up and down from the middle of the screen. The
// artwork is designed for that part (see Layout).
constexpr float kDesignReach = 620.0f;
constexpr float kScreenMiddle = 202.0f;
constexpr float kAboveMiddle = 302.0f;
constexpr float kBelowMiddle = 338.0f;

constexpr float kPixelsPerUnit = 2.0f;
constexpr int kPanelSize = 256;
constexpr int kPictureSize = 2 * kPanelSize; // The title picture, across and down.

// The title picture has a black band at the top and bottom. Where the
// artwork between them starts and ends, in the doors' coordinates.
constexpr float kPictureTop = 54.5f * kDoorsHeight / kPictureSize;
constexpr float kPictureBottom = 431.0f * kDoorsHeight / kPictureSize;

// ---- Small tools ----

struct Point {
    float x = 0;
    float y = 0;
};

Point operator+(Point a, Point b) {
    return {a.x + b.x, a.y + b.y};
}
Point operator-(Point a, Point b) {
    return {a.x - b.x, a.y - b.y};
}
Point operator*(Point a, float times) {
    return {a.x * times, a.y * times};
}
float dot(Point a, Point b) {
    return a.x * b.x + a.y * b.y;
}
float length(Point a) {
    return std::sqrt(dot(a, a));
}
Point turned(Point a, float radians) {
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    return {a.x * c - a.y * s, a.x * s + a.y * c};
}

// How the artwork is laid out for the player's screen. A wider field of view
// makes the doors smaller, so more has to be painted around them. The
// paintings on both sides then grow with that space and stay at its outer
// edges, with plain brush strokes between them and the doors.
struct Layout {
    float reach = kDesignReach; // How far out beside the doors it is painted.
    float top = kScreenMiddle - kAboveMiddle;
    float bottom = kScreenMiddle + kBelowMiddle;
    float pixelsPerUnit = kPixelsPerUnit;
    float larger = 1; // The size of the paintings, against the design.

    static Layout forScreen(float widthOverHeight, float fieldOfView) {
        // The title screen's own field of view, from top to bottom.
        constexpr float kTitleView = 0.859f;
        constexpr float kDesignShape = 32.0f / 9.0f;
        Layout layout;

        // How many times more of the doors' plane is seen up and down.
        const float more =
            std::max(1.0f, std::tan(fieldOfView * kTitleView / 2) / std::tan(kTitleView / 2));
        layout.top = kScreenMiddle - kAboveMiddle * more;
        layout.bottom = kScreenMiddle + kBelowMiddle * more;
        layout.pixelsPerUnit = kPixelsPerUnit / more;
        const float across =
            (kMiddle + kDesignReach) * more * widthOverHeight / kDesignShape - kMiddle;
        layout.reach = std::max(kDesignReach, across);

        // Between growing as much as the space beside the doors, which grows
        // most, and as much as the view.
        const float space = layout.reach / kDesignReach;
        layout.larger = std::min(space, (space + more) / 2);
        return layout;
    }

    // Where in the design a point of the doors' plane is.
    Point inDesign(Point p) const {
        const float outerEdge = p.x < kMiddle ? -reach : kDoorsWidth + reach;
        const float designEdge = p.x < kMiddle ? -kDesignReach : kDoorsWidth + kDesignReach;
        return {designEdge + (p.x - outerEdge) / larger,
                kScreenMiddle + (p.y - kScreenMiddle) / larger};
    }
};

struct Colour {
    float r = 0;
    float g = 0;
    float b = 0;
};

Colour mix(Colour a, Colour b, float amount) {
    return {a.r + (b.r - a.r) * amount, a.g + (b.g - a.g) * amount, a.b + (b.b - a.b) * amount};
}

// 0 below from, 1 above to, and smoothly between. from may be the larger.
float step(float from, float to, float value) {
    const float t = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// The paint's colours.
constexpr Colour kOrange = {0.89f, 0.48f, 0.05f};
constexpr Colour kAmber = {0.97f, 0.66f, 0.08f};
constexpr Colour kYellow = {1.00f, 0.80f, 0.16f};
constexpr Colour kRed = {0.77f, 0.24f, 0.05f};
constexpr Colour kDarkRed = {0.60f, 0.17f, 0.05f};
constexpr Colour kPurple = {0.50f, 0.37f, 0.47f};
constexpr Colour kLogoEdgeBlue = {0.39f, 0.71f, 0.90f};

// ---- Random patterns, the same every time ----

std::uint32_t scrambled(std::int32_t x, std::int32_t y, std::uint32_t seed) {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 0x8DA6B343u ^
                      static_cast<std::uint32_t>(y) * 0xD8163841u ^ seed * 0xCB1AB31Fu;
    h = (h ^ (h >> 15)) * 0x2C1B3C6Du;
    h = (h ^ (h >> 12)) * 0x297A2D39u;
    return h ^ (h >> 15);
}

// 0 to 1.
float random(std::int32_t x, std::int32_t y, std::uint32_t seed) {
    return static_cast<float>(scrambled(x, y, seed) >> 8) / 16777216.0f;
}

// Smooth hills and valleys about 1 apart, 0 to 1.
float smoothNoise(Point p, std::uint32_t seed) {
    const float floorX = std::floor(p.x);
    const float floorY = std::floor(p.y);
    const auto x = static_cast<std::int32_t>(floorX);
    const auto y = static_cast<std::int32_t>(floorY);
    const float acrossRaw = p.x - floorX;
    const float downRaw = p.y - floorY;
    const float across = acrossRaw * acrossRaw * (3 - 2 * acrossRaw);
    const float down = downRaw * downRaw * (3 - 2 * downRaw);
    const float top = std::lerp(random(x, y, seed), random(x + 1, y, seed), across);
    const float bottom = std::lerp(random(x, y + 1, seed), random(x + 1, y + 1, seed), across);
    return std::lerp(top, bottom, down);
}

// Smooth noise with finer and finer detail added, about 0 to 1.
float roughNoise(Point p, std::uint32_t seed, int layers) {
    float sum = 0;
    float weight = 0.5f;
    float total = 0;
    for (int i = 0; i < layers; ++i) {
        sum += weight * smoothNoise(p, seed + static_cast<std::uint32_t>(i));
        total += weight;
        weight *= 0.5f;
        p = turned(p, 0.6f) * 2.03f;
    }
    return sum / total;
}

// How much of a point is under drops of paint: one drop, of a random size,
// in some of the squares of a grid. amount (0 to 1) is how many have one.
float drops(Point p, float spacing, float amount, std::uint32_t seed) {
    const Point cell = p * (1.0f / spacing);
    const auto x = static_cast<std::int32_t>(std::floor(cell.x));
    const auto y = static_cast<std::int32_t>(std::floor(cell.y));
    float covered = 0;
    for (std::int32_t row = y - 1; row <= y + 1; ++row) {
        for (std::int32_t column = x - 1; column <= x + 1; ++column) {
            if (random(column, row, seed) >= amount) {
                continue; // No drop in this square.
            }

            const Point centre = {static_cast<float>(column) + random(column, row, seed + 1),
                                  static_cast<float>(row) + random(column, row, seed + 2)};
            const float size = random(column, row, seed + 3);

            const float radius = spacing * (0.06f + 0.36f * size * size * size * size);
            const Point from = (cell - centre) * spacing;
            if (dot(from, from) > 2 * radius * radius + 1) {
                continue; // Too far away, whatever its shape.
            }

            // Not quite round.
            const float wobble = 0.75f + 0.5f * smoothNoise(p * (2.2f / spacing), seed + 4);
            const float distance = length(from) * wobble;
            covered = std::max(covered, step(radius + 0.4f, radius - 0.4f, distance));
        }
    }

    return covered;
}

// Splattered paint: ragged patches where density is high, breaking up into
// drops where it is low. density and the result are 0 to 1.
float splatter(Point p, float density, std::uint32_t seed) {
    if (density <= 0) {
        return 0;
    }
    const float ragged = roughNoise(p * (1 / 26.0f), seed, 5);
    const float edge = 0.78f - 0.56f * density;
    const float patch = step(edge - 0.012f, edge + 0.012f, ragged);
    if (patch >= 1) {
        return 1;
    }
    const float large = drops(p, 15.0f, density * 0.75f, seed + 20);
    const float small = drops(p, 6.0f, density * 0.8f, seed + 30);
    return std::max({patch, large, small});
}

// Dry brush strokes along a direction: long thin streaks. 0 to 1.
float brush(Point p, float radians, float density, std::uint32_t seed) {
    if (density <= 0) {
        return 0;
    }
    const Point along = turned(p, -radians);
    const float streaks = 0.65f * roughNoise({along.x / 210.0f, along.y / 11.0f}, seed, 3) +
                          0.35f * smoothNoise({along.x / 90.0f, along.y / 2.6f}, seed + 9);
    const float edge = 0.86f - 0.62f * density;
    return step(edge - 0.02f, edge + 0.02f, streaks);
}

// Printed dots on a slanted grid, larger where density is high.
float printedDots(Point p, float spacing, float density) {
    if (density <= 0) {
        return 0;
    }
    const Point cell = turned(p, 0.6f) * (1.0f / spacing);
    const Point fromCentre = {cell.x - std::round(cell.x), cell.y - std::round(cell.y)};
    const float radius = 0.62f * std::sqrt(density) * spacing;
    return step(radius + 0.5f, radius - 0.5f, length(fromCentre) * spacing);
}

// ---- Shapes, as the distance to their edge (negative inside) ----

// A rounded bar from one point to another, with its own radius at each.
float bar(Point p, Point from, Point to, float fromRadius, float toRadius) {
    const Point line = to - from;
    const float along = std::clamp(dot(p - from, line) / dot(line, line), 0.0f, 1.0f);
    return length(p - (from + line * along)) - std::lerp(fromRadius, toRadius, along);
}

// A smooth curve through points, drawn with a pen whose width changes.
struct PenPoint {
    Point at;
    float radius;
};
float penStroke(Point p, const std::vector<PenPoint>& points) {
    float nearest = 1e9f;
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        nearest = std::min(nearest, bar(p, points[i].at, points[i + 1].at, points[i].radius,
                                        points[i + 1].radius));
    }
    return nearest;
}

// Joins the points a curve is given by with many short lines.
std::vector<PenPoint> smoothCurve(std::initializer_list<PenPoint> given) {
    const std::vector<PenPoint> knots(given);
    std::vector<PenPoint> points;
    constexpr int kSteps = 14;
    const auto knot = [&knots](std::ptrdiff_t i) {
        return knots[static_cast<std::size_t>(
            std::clamp<std::ptrdiff_t>(i, 0, std::ssize(knots) - 1))];
    };

    for (std::ptrdiff_t i = 0; i + 1 < std::ssize(knots); ++i) {
        const PenPoint a = knot(i - 1);
        const PenPoint b = knot(i);
        const PenPoint c = knot(i + 1);
        const PenPoint d = knot(i + 2);
        for (int s = 0; s < kSteps; ++s) {
            // A Catmull-Rom curve, which passes through every point given.
            const float t = static_cast<float>(s) / kSteps;
            const float t2 = t * t;
            const float t3 = t2 * t;
            const Point at = (b.at * 2.0f + (c.at - a.at) * t +
                              (a.at * 2.0f - b.at * 5.0f + c.at * 4.0f - d.at) * t2 +
                              (b.at * 3.0f - a.at - c.at * 3.0f + d.at) * t3) *
                             0.5f;
            points.push_back({at, std::lerp(b.radius, c.radius, t)});
        }
    }

    points.push_back(knots.back());
    return points;
}

// A snowboarder in mid air, grabbing the board. About 200 across, around
// (0, 0).
float snowboarder(Point p) {
    float d = 1e9f;
    const auto add = [&](Point from, Point to, float fromRadius, float toRadius) {
        d = std::min(d, bar(p, from, to, fromRadius, toRadius));
    };

    // The board, tips turned up.
    add({-70, 74}, {58, 12}, 8.5f, 8.5f);
    add({-70, 74}, {-88, 78}, 8.5f, 6.5f);
    add({58, 12}, {75, -2}, 8.5f, 6.5f);

    // Boots and legs, knees bent.
    add({-44, 54}, {-36, 44}, 10, 9);
    add({-40, 46}, {-46, 8}, 10, 12);
    add({-46, 8}, {-8, -14}, 12.5f, 14);
    add({30, 18}, {28, 6}, 10, 9);
    add({28, 8}, {34, -28}, 10, 12);
    add({34, -28}, {-4, -16}, 12.5f, 14);

    // Body, leaning forward, and the jacket's hem.
    add({-4, -16}, {-14, -52}, 16, 17);
    add({-14, -52}, {-16, -60}, 18, 14);

    // Head and hood.
    add({-20, -80}, {-24, -84}, 12, 11);
    add({-16, -66}, {-19, -76}, 9, 9);

    // The front arm down to the board, the other one out behind.
    add({-24, -56}, {-42, -26}, 8.5f, 7.5f);
    add({-42, -26}, {-22, 34}, 7.5f, 6);
    add({-22, 34}, {-18, 44}, 6.5f, 6);
    add({-4, -58}, {30, -74}, 8.5f, 7);
    add({30, -74}, {58, -100}, 7, 5.5f);
    add({58, -100}, {64, -107}, 6.5f, 5);
    return d;
}

// ---- The title picture ----

using Images = std::array<std::shared_ptr<const game_window::TextureImage>, kPanels>;

// The four textures as one picture.
class TitlePicture {
  public:
    explicit TitlePicture(const Images& panels) : panels_(panels) {
        measureEdges();
        findLetters();
    }

    // The picture's colour beside a door, going down: that of its edge,
    // blurred, for the artwork to carry on from.
    Colour besideLeft(float y) const {
        return edgeAt(leftEdge_, y);
    }
    Colour besideRight(float y) const {
        return edgeAt(rightEdge_, y);
    }
    // And above the doors, going across.
    Colour above(float x) const {
        return edgeAt(topEdge_, x * kPictureSize / kDoorsWidth * kDoorsHeight / kPictureSize);
    }

    // How far a point is inside the logo's white SSX letters: 1 inside, 0
    // away from them, and smoothly between near their edges. x and y are in
    // the picture's pixels.
    float letters(float x, float y) const {
        return sampled(letters_, x, y);
    }
    // The same for the letters grown outwards on all sides.
    float lettersOutline(float x, float y) const {
        return sampled(outline_, x, y);
    }

  private:
    using Edge = std::array<Colour, kPictureSize>;
    using Mask = std::vector<float>; // kPictureSize x kPictureSize.

    Colour pixel(int x, int y) const {
        x = std::clamp(x, 0, kPictureSize - 1);
        y = std::clamp(y, 0, kPictureSize - 1);
        const int panel = (x / kPanelSize) * 2 + y / kPanelSize;
        const std::uint32_t rgba =
            panels_[static_cast<std::size_t>(panel)]
                ->pixels[static_cast<std::size_t>((y % kPanelSize) * kPanelSize + x % kPanelSize)];
        return {static_cast<float>(rgba & 0xFF) / 255.0f,
                static_cast<float>((rgba >> 8) & 0xFF) / 255.0f,
                static_cast<float>((rgba >> 16) & 0xFF) / 255.0f};
    }

    static Colour edgeAt(const Edge& edge, float unitsDown) {
        const float position = unitsDown * kPictureSize / kDoorsHeight;
        return edge[static_cast<std::size_t>(
            std::clamp(position, 0.0f, static_cast<float>(kPictureSize - 1)))];
    }

    void measureEdges() {
        // Rows and columns a little way in, past the picture's dark border.
        constexpr int kIn = 34;
        constexpr int kFirstRow = 62;
        constexpr int kLastRow = 424;
        constexpr int kBlur = 48;
        for (int i = 0; i < kPictureSize; ++i) {
            Colour left;
            Colour right;
            Colour top;

            float topCount = 0;
            for (int b = -kBlur; b <= kBlur; ++b) {
                const int row = std::clamp(i + b, kFirstRow, kLastRow);
                const int column = std::clamp(i + b, kIn, kPictureSize - 1 - kIn);
                constexpr float kShare = 1.0f / (2 * kBlur + 1);
                const auto add = [](Colour& sum, Colour c) {
                    sum = {sum.r + c.r * kShare, sum.g + c.g * kShare, sum.b + c.b * kShare};
                };

                add(left, pixel(kIn, row));
                add(right, pixel(kPictureSize - 1 - kIn, row));

                // The logo reaches the top edge: only its surroundings count.
                const Colour above = pixel(column, kFirstRow);
                if (above.b < 0.5f * above.r) {
                    add(top, above);
                    topCount += kShare;
                }
            }

            if (topCount > 0) {
                top = {top.r / topCount, top.g / topCount, top.b / topCount};
            }

            const auto index = static_cast<std::size_t>(i);
            leftEdge_[index] = left;
            rightEdge_[index] = right;
            topEdge_[index] = top;
        }
    }

    void findLetters() {
        // The part of the picture that holds the white letters.
        constexpr int kLeft = 110;
        constexpr int kRight = 253;
        constexpr int kLettersTop = 84;
        constexpr int kLettersBottom = 238;
        Mask white(kPictureSize * kPictureSize, 0.0f);
        for (int y = kLettersTop; y < kLettersBottom; ++y) {
            for (int x = kLeft; x < kRight; ++x) {
                const Colour c = pixel(x, y);
                white[index(x, y)] = step(0.62f, 0.92f, std::min(c.r, c.b));
            }
        }

        letters_ = blurred(white, 1);

        // Grown: the most of any pixel nearby.
        constexpr int kGrow = 13;
        Mask grown(kPictureSize * kPictureSize, 0.0f);
        for (int y = kLettersTop - kGrow; y < kLettersBottom + kGrow; ++y) {
            for (int x = kLeft - kGrow; x < kRight + kGrow; ++x) {
                float most = 0;
                for (int down = -kGrow; down <= kGrow; ++down) {
                    for (int across = -kGrow; across <= kGrow; ++across) {
                        // The picture's pixels are twice as wide as tall.
                        if (4 * across * across + down * down <= kGrow * kGrow) {
                            most = std::max(most, white[index(x + across, y + down)]);
                        }
                    }
                }

                grown[index(x, y)] = most;
            }
        }

        outline_ = blurred(grown, 1);
    }

    static std::size_t index(int x, int y) {
        return static_cast<std::size_t>(y * kPictureSize + x);
    }

    static Mask blurred(const Mask& mask, int by) {
        Mask result(mask.size(), 0.0f);
        const float share = 1.0f / static_cast<float>((2 * by + 1) * (2 * by + 1));
        for (int y = by; y < kPictureSize - by; ++y) {
            for (int x = by; x < kPictureSize - by; ++x) {
                float sum = 0;
                for (int down = -by; down <= by; ++down) {
                    for (int across = -by; across <= by; ++across) {
                        sum += mask[index(x + across, y + down)];
                    }
                }
                result[index(x, y)] = sum * share;
            }
        }
        return result;
    }

    static float sampled(const Mask& mask, float x, float y) {
        if (!(x >= 0 && y >= 0 && x < kPictureSize - 1 && y < kPictureSize - 1)) {
            return 0;
        }
        const int left = static_cast<int>(x);
        const int top = static_cast<int>(y);
        const float across = x - static_cast<float>(left);
        const float down = y - static_cast<float>(top);
        return std::lerp(
            std::lerp(mask[index(left, top)], mask[index(left + 1, top)], across),
            std::lerp(mask[index(left, top + 1)], mask[index(left + 1, top + 1)], across), down);
    }

    const Images& panels_;
    Edge leftEdge_;
    Edge rightEdge_;
    Edge topEdge_;
    Mask letters_;
    Mask outline_;
};

// ---- The artwork ----

struct Painted {
    Colour colour;
    float cover = 1; // 0 leaves the title picture as it is.
};

class Painter {
  public:
    Painter(const Images& panels, const Layout& layout) : picture_(panels), layout_(layout) {}

    // The artwork at a point in the doors' coordinates.
    Painted at(Point p) const {
        const bool left = p.x < kMiddle;
        // How far out from the doors' side: negative on the doors.
        const float out = left ? -p.x : p.x - kDoorsWidth;
        const float covered = cover(p, out);
        // Nothing to work out where the title picture shows, or in the black
        // below it.
        if (covered <= 0 || (out < -20.0f && p.y > kPictureBottom)) {
            return {{0, 0, 0}, covered};
        }

        // Near the title picture its own colours, further out the paint's.
        const float vivid = step(-60.0f, 120.0f, out);
        const Colour beside = left ? picture_.besideLeft(p.y) : picture_.besideRight(p.y);
        const Colour near = mix(picture_.above(p.x), beside, step(-60.0f, 0.0f, out));
        // The strokes all over grow around the doors' middle, so that the
        // left and the right side meet there.
        const Point stroke = {kMiddle + (p.x - kMiddle) / layout_.larger,
                              kScreenMiddle + (p.y - kScreenMiddle) / layout_.larger};
        const float cloud = roughNoise(stroke * (1 / 170.0f), 3, 3);
        const Colour paint = mix(kOrange, kAmber, step(0.3f, 0.7f, cloud));
        Colour colour = mix(near, paint, vivid);
        // Broad, faint sweeps, as on the picture.
        const float turning = left ? 0.0f : step(-150.0f, 60.0f, out);
        const float sweep =
            std::lerp(turning < 1 ? brush(stroke, 0.5f, 0.52f, 40) : 0.0f,
                      turning > 0 ? brush(stroke, -0.62f, 0.52f, 40) : 0.0f, turning);
        colour = mix(colour, mix(colour, kYellow, 0.35f), sweep * (0.35f + 0.4f * vivid));

        const float beyondDoor = step(0.0f, 120.0f, out);
        if (left) {
            paintLeft(layout_.inDesign(p), beyondDoor, colour);
        } else {
            paintRight(layout_.inDesign(p), beyondDoor, colour);
        }
        if (p.y < kPictureTop + 1.0f) {
            paintLogoTip(p, colour);
        }
        return {fadedAtBottom(p, out, colour), covered};
    }

  private:
    // Both take a point in the design, and how far it is from the title
    // picture's soft edge: 0 at the door, 1 well beside it.
    void paintLeft(Point p, float vivid, Colour& colour) const {
        // Red paint down from the top left corner.
        const float corner = step(330.0f, 40.0f, length(p - Point{-560, -60}));
        colour = mix(colour, kRed, 0.85f * splatter(p, corner, 60));
        // Yellow paint above the letters.
        const float yellow = step(210.0f, 20.0f, length(p - Point{-235, 5}));
        colour = mix(colour, kYellow, 0.75f * splatter(p, 0.85f * yellow, 80));
        // A red bolt from the letters down to the bottom left corner.
        const float bolt = std::min(bar(p, {-95, 235}, {-330, 330}, 2, 46),
                                    bar(p, {-330, 330}, {-640, 480}, 46, 4));
        const float ragged = 26.0f * (roughNoise(p * (1 / 30.0f), 95, 4) - 0.5f);
        colour = mix(colour, kRed, 0.8f * step(1.5f, -1.5f, bolt + ragged));
        const float underBolt = step(150.0f, 10.0f, std::abs(p.y - 380.0f + 0.35f * (p.x + 330)));
        colour = mix(colour, kYellow, 0.7f * vivid * splatter(p, 0.6f * underBolt, 110));

        // The letters from the title picture's logo, twice as large, printed
        // over the paint and worn away in places.
        constexpr float kLarger = 1.95f;
        constexpr Point kLettersMiddle = {182, 162}; // In the picture's pixels.
        constexpr Point kPrintedAt = {-262, 158};
        const Point fromMiddle = (p - kPrintedAt) * (1 / kLarger);
        const float x = kLettersMiddle.x + fromMiddle.x * kPictureSize / kDoorsWidth;
        const float y = kLettersMiddle.y + fromMiddle.y * kPictureSize / kDoorsHeight;
        const float outline = step(0.40f, 0.60f, picture_.lettersOutline(x, y));
        const float inside = step(0.40f, 0.60f, picture_.letters(x, y));
        const float worn = outline > 0 ? splatter(p + Point{900, 0}, 0.16f, 130) : 0.0f;
        colour = mix(colour, kDarkRed, 0.88f * outline * (1 - 0.6f * worn));
        const float light = roughNoise(p * (1 / 60.0f), 150, 3);
        colour = mix(colour, mix(kOrange, kYellow, step(0.3f, 0.75f, light)),
                     inside * (1 - 0.7f * worn));

        // A few drops beside them.
        const float clear = vivid * (1 - outline);
        if (clear <= 0) {
            return;
        }
        colour = mix(colour, kYellow, 0.8f * clear * drops(p, 24.0f, 0.3f, 170));
        colour = mix(colour, kDarkRed, 0.7f * clear * drops(p, 19.0f, 0.25f, 180));
    }

    void paintRight(Point p, float vivid, Colour& colour) const {
        const Point q = {p.x - kDoorsWidth, p.y}; // From the right door's top right corner.

        // A bright yellow sweep up to the right, with red strokes along it.
        const float across = q.y - 330.0f + 0.62f * q.x;
        const float sweep = step(120.0f, 0.0f, std::abs(across - 30));
        colour = mix(colour, kYellow, 0.9f * vivid * brush(p, -0.555f, 0.95f * sweep, 200));
        const float strokes = step(46.0f, 0.0f, std::abs(across + 62));
        colour = mix(colour, kRed, 0.85f * vivid * brush(p, -0.555f, 0.85f * strokes, 220));

        // Red paint in the top right corner, breaking up into printed dots.
        const float corner = step(330.0f, 60.0f, length(q - Point{590, -40}));
        colour = mix(colour, kRed, 0.9f * splatter(p, 0.95f * step(0.35f, 1.0f, corner), 240));
        colour = mix(colour, kDarkRed, 0.75f * printedDots(p, 9.0f, 0.75f * corner));

        // The snowboarder.
        constexpr Point kRiderAt = {285, 135};
        const Point fromRider = q - kRiderAt;
        const float rider =
            length(fromRider) < 160 ? snowboarder(turned(fromRider, -0.12f) * (1 / 1.12f)) : 100.0f;
        const float worn = rider < 1 ? splatter(p + Point{400, 90}, 0.1f, 260) : 0.0f;
        colour = mix(colour, mix(kRed, kDarkRed, 0.45f),
                     0.85f * step(1.0f, -1.0f, rider) * (1 - 0.7f * worn));

        // A purple swoosh along the bottom right.
        static const std::vector<PenPoint> kSwoosh = smoothCurve({{{120, 372}, 1},
                                                                  {{215, 316}, 9},
                                                                  {{330, 280}, 17},
                                                                  {{430, 283}, 23},
                                                                  {{468, 322}, 24},
                                                                  {{420, 372}, 19},
                                                                  {{352, 408}, 12},
                                                                  {{330, 428}, 10},
                                                                  {{400, 420}, 14},
                                                                  {{520, 376}, 19},
                                                                  {{700, 296}, 22}});
        const bool nearSwoosh = q.x > 100 && q.y > 240 && q.y < 460;
        const float swoosh = !nearSwoosh ? 100.0f
                                         : penStroke(q, kSwoosh) +
                                               5.0f * (roughNoise(p * (1 / 9.0f), 280, 3) - 0.5f);
        colour = mix(colour, kPurple, 0.88f * step(1.0f, -1.0f, swoosh));

        // Dots over the bottom right corner, and a few drops everywhere.
        const float low = step(260.0f, 30.0f, length(q - Point{560, 470}));
        colour = mix(colour, kRed, 0.8f * printedDots(p, 8.0f, 0.7f * low));
        const float clear = vivid * step(4.0f, 12.0f, std::min(rider, swoosh));
        if (clear <= 0) {
            return;
        }
        colour = mix(colour, kYellow, 0.8f * clear * drops(p, 24.0f, 0.25f, 300));
        colour = mix(colour, kDarkRed, 0.7f * clear * drops(p, 19.0f, 0.25f, 310));
    }

    // The title picture's top edge cuts off the logo's highest point: paints
    // the rest of it.
    static void paintLogoTip(Point p, Colour& colour) {
        constexpr float kAcross = kDoorsWidth / kPictureSize;
        constexpr float kDown = kDoorsHeight / kPictureSize;
        constexpr Point kTip = {288.4f * kAcross, 45.5f * kDown};
        constexpr Point kLeftFoot = {273.5f * kAcross, 54.5f * kDown};
        constexpr Point kRightFoot = {284.8f * kAcross, 54.5f * kDown};
        const auto beside = [p](Point from, Point to) {
            const Point line = to - from;
            const Point normal = {line.y, -line.x};
            return dot(p - from, normal) / length(normal);
        };

        // The distance outside the tip's two sides.
        const float outside = std::max(beside(kLeftFoot, kTip), beside(kTip, kRightFoot));
        const Colour glow = {1.0f, 0.86f, 0.58f};
        colour = mix(colour, glow, 0.75f * step(15.0f, 0.0f, std::max(outside, 0.0f)));
        colour = mix(colour, kLogoEdgeBlue, step(0.5f, -0.5f, outside));
    }

    // Black behind the menu's text at the bottom, less so out to the sides.
    Colour fadedAtBottom(Point p, float out, Colour colour) const {
        const float larger = layout_.larger;
        const float side = step(-20.0f, 520.0f, kDesignReach - (layout_.reach - out) / larger);
        const float uneven =
            70.0f * larger * side * (roughNoise(p * (1 / (130.0f * larger)), 330, 2) - 0.5f);
        const float end = kPictureBottom + 330.0f * larger * side + uneven;
        const float start =
            std::max(end - 10.0f - 200.0f * larger * std::sqrt(side), kPictureBottom);
        const float light = step(std::max(end, start + 1.0f), start, p.y);
        return {colour.r * light, colour.g * light, colour.b * light};
    }

    // How much the artwork covers: nothing on the title picture itself, all
    // beside it, and a soft, uneven change between.
    static float cover(Point p, float out) {
        const float uneven = roughNoise(p * (1 / 22.0f), 350, 4) - 0.5f;
        const float beside = step(-98.0f, -42.0f, out + 60.0f * uneven);
        // The logo reaches the top edge: a thin change there.
        constexpr float kTipAcross = 280.0f * kDoorsWidth / kPictureSize;
        const float soft = 1.5f + 17.0f * step(24.0f, 110.0f, std::abs(p.x - kTipAcross));
        const float above =
            step(kPictureTop + soft, kPictureTop + 0.25f * soft, p.y + soft * 1.2f * uneven);
        const float below = step(kPictureBottom - 0.5f, kPictureBottom + 0.5f, p.y);
        return std::max({beside, p.y < kPictureTop ? 1.0f : above, below});
    }

    TitlePicture picture_;
    Layout layout_;
};

std::uint32_t packed(const Painted& painted) {
    const auto byte = [](float value) {
        return static_cast<std::uint32_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return byte(painted.colour.r) | (byte(painted.colour.g) << 8) | (byte(painted.colour.b) << 16) |
           (byte(painted.cover) << 24);
}

// Paints one image, split between the processor's cores.
void paint(game_window::TextureImage& image, const Painter& painter, const Layout& layout,
           float left) {
    // Leave a core for the game and one for the window.
    const int threadCount =
        std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 2, 4, 12);
    const auto paintRows = [&](int first) {
        for (int y = first; y < static_cast<int>(image.height); y += threadCount) {
            for (int x = 0; x < static_cast<int>(image.width); ++x) {
                const Point p = {left + (static_cast<float>(x) + 0.5f) / layout.pixelsPerUnit,
                                 layout.top +
                                     (static_cast<float>(y) + 0.5f) / layout.pixelsPerUnit};
                image.pixels[static_cast<std::size_t>(y) * image.width +
                             static_cast<std::size_t>(x)] = packed(painter.at(p));
            }
        }
    };

    std::vector<std::thread> threads;
    for (int i = 1; i < threadCount; ++i) {
        threads.emplace_back(paintRows, i);
    }

    paintRows(0);
    for (std::thread& thread : threads) {
        thread.join();
    }
}

// The artwork for each door, from the doors' middle out to the layout's reach
// beside them. Made on the texture decoder's threads.
struct Artwork {
    Layout layout;
    std::shared_ptr<game_window::TextureImage> left;
    std::shared_ptr<game_window::TextureImage> right;

    bool started() const {
        return left != nullptr;
    }
    bool ready() const {
        // Both are done together.
        return started() &&
               left->decoded.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }
};

Artwork makeArtwork(const Images& panels) {
    const Layout layout =
        Layout::forScreen(game_window::sceneStretch() * 4.0f / 3.0f, game_window::fieldOfView());
    const auto make = [&layout] {
        auto image = std::make_shared<game_window::TextureImage>();
        image->width = static_cast<std::uint32_t>((kMiddle + layout.reach) * layout.pixelsPerUnit);
        image->height =
            static_cast<std::uint32_t>((layout.bottom - layout.top) * layout.pixelsPerUnit);
        image->pixels.resize(static_cast<std::size_t>(image->width) * image->height);
        return image;
    };

    Artwork artwork{layout, make(), make()};

    // Made once and kept until the game is closed (the job and the images
    // hold each other).
    const std::shared_future<void> done =
        texture_decoder::runLater([panels, layout, left = artwork.left, right = artwork.right] {
            const auto start = std::chrono::steady_clock::now();

            for (const auto& panel : panels) {
                panel->waitUntilDecoded();
            }

            const Painter painter(panels, layout);
            paint(*left, painter, layout, -layout.reach);
            paint(*right, painter, layout, kMiddle);
            const std::chrono::duration<double> took = std::chrono::steady_clock::now() - start;
            char line[80];
            std::snprintf(line, sizeof(line),
                          "Painted the artwork around the title picture in %.1f s", took.count());
            retricky::core::logInfo("title", line);
        });
    artwork.left->decoded = done;
    artwork.right->decoded = done;
    return artwork;
}

// ---- Reading the title picture from the disc's files ----

// The archive with the front end's models and textures, and the file in it
// that holds the title picture's panels.
constexpr const char* kFrontEndArchive = "data/models/ssxfe.big";
constexpr const char* kFrontEndTextures = "data/models/ssxfe.xsh";

std::uint32_t littleEndian(std::span<const std::uint8_t> bytes, std::size_t at, int size) {
    std::uint32_t value = 0;
    for (int i = 0; i < size && at + static_cast<std::size_t>(i) < bytes.size(); ++i) {
        value |= std::uint32_t{bytes[at + static_cast<std::size_t>(i)]} << (8 * i);
    }
    return value;
}

// Finds the four panels in a texture file (.xsh). It starts with "SHPX", its
// size, the number of textures and "G295" or the like, 4 bytes each, then for
// each texture a 4-letter name and 4 bytes saying where it starts. A texture
// has a 16-byte header: its format in byte 0, its width and height in bytes
// 4 to 7. Panels not found are left empty.
Images findPanels(std::span<const std::uint8_t> file) {
    constexpr std::size_t kListStart = 16;
    constexpr std::size_t kTextureHeaderSize = 16;
    constexpr std::uint32_t kFileDxt1 = 0x60;

    // The panels as the game gives them to Direct3D: DXT1, 4 mip levels,
    // 256 (2 to the power of 8) pixels each way.
    constexpr std::uint32_t kPanelFormat = (8u << 24) | (8u << 20) | (4u << 16) | (0x0Cu << 8);
    xbox_texture::Description panelTexture;
    xbox_texture::describe(kPanelFormat, 0, panelTexture);
    const std::size_t panelBytes = panelTexture.allLevelsSize();

    Images panels;
    const std::size_t listEnd = kListStart + std::size_t{8} * littleEndian(file, 8, 4);
    for (std::size_t entry = kListStart; entry < std::min(listEnd, file.size()); entry += 8) {
        const std::size_t start = littleEndian(file, entry + 4, 4);
        if (start + kTextureHeaderSize + panelBytes > file.size() ||
            littleEndian(file, start, 1) != kFileDxt1 ||
            littleEndian(file, start + 4, 2) != kPanelSize ||
            littleEndian(file, start + 6, 2) != kPanelSize) {
            continue;
        }

        const auto content = file.subspan(start + kTextureHeaderSize, panelBytes);
        if (const std::optional<Panel> panel = panelWithHash(hashOfContents(content))) {
            auto image = std::make_shared<game_window::TextureImage>();
            image->width = kPanelSize;
            image->height = kPanelSize;
            image->pixels = xbox_texture::decode(panelTexture, content);
            panels[*panel] = std::move(image);
        }
    }

    return panels;
}

bool allFound(const Images& panels) {
    return std::all_of(panels.begin(), panels.end(), [](const auto& panel) { return panel; });
}

// The panels from the player's game files. Any not found are empty.
Images readPanels(const std::filesystem::path& gameData) {
    std::ifstream file(gameData / kFrontEndArchive, std::ios::binary);
    const std::vector<char> archive{std::istreambuf_iterator<char>(file),
                                    std::istreambuf_iterator<char>()};
    const auto textures = game_archive::readFile(
        {reinterpret_cast<const std::uint8_t*>(archive.data()), archive.size()}, kFrontEndTextures);
    return textures ? findPanels(*textures) : Images{};
}

// ---- The template for a title picture ----

// The four panels as one picture.
game_window::TextureImage wholePicture(const Images& panels) {
    game_window::TextureImage whole;
    whole.width = kPictureSize;
    whole.height = kPictureSize;
    whole.pixels.reserve(static_cast<std::size_t>(kPictureSize) * kPictureSize);
    for (int y = 0; y < kPictureSize; ++y) {
        for (const int column : {0, 1}) {
            const auto panel = static_cast<std::size_t>(column * 2 + y / kPanelSize);
            const auto line = panels[panel]->pixels.begin() +
                              static_cast<std::ptrdiff_t>(y % kPanelSize) * kPanelSize;
            whole.pixels.insert(whole.pixels.end(), line, line + kPanelSize);
        }
    }
    return whole;
}

// An image's colour at a place from 0 to 1 across and down, blended from the
// four pixels around it.
Colour colourAt(const game_window::TextureImage& image, float across, float down) {
    const auto position = [](float place, std::uint32_t size) {
        return std::clamp(place * static_cast<float>(size) - 0.5f, 0.0f,
                          static_cast<float>(size) - 1.001f);
    };

    const float x = position(across, image.width);
    const float y = position(down, image.height);
    const auto left = static_cast<std::size_t>(x);
    const auto top = static_cast<std::size_t>(y);
    const auto pixel = [&image](std::size_t column, std::size_t row) {
        const std::uint32_t rgba = image.pixels[row * image.width + column];
        const auto channel = [rgba](int shift) {
            return static_cast<float>((rgba >> shift) & 0xFF) / 255.0f;
        };

        return Colour{channel(0), channel(8), channel(16)};
    };

    const float right = x - static_cast<float>(left);
    const float below = y - static_cast<float>(top);
    return mix(mix(pixel(left, top), pixel(left + 1, top), right),
               mix(pixel(left, top + 1), pixel(left + 1, top + 1), right), below);
}

// Paints the title picture and the artwork around it as one image.
game_window::TextureImage paintTemplate(const Images& panels) {
    constexpr float kTemplatePixelsPerUnit = 4.0f; // Sharp on a 4K screen.
    Layout layout;
    layout.pixelsPerUnit = kTemplatePixelsPerUnit;
    game_window::TextureImage image;
    image.width = static_cast<std::uint32_t>(title_picture::kWidth * kTemplatePixelsPerUnit);
    image.height = static_cast<std::uint32_t>(title_picture::kHeight * kTemplatePixelsPerUnit);
    image.pixels.resize(static_cast<std::size_t>(image.width) * image.height);
    paint(image, Painter(panels, layout), layout, title_picture::kLeft);

    // The title picture goes behind the artwork, which leaves it uncovered.
    const game_window::TextureImage behind = wholePicture(panels);
    std::size_t index = 0;
    for (std::uint32_t y = 0; y < image.height; ++y) {
        const float down =
            (title_picture::kTop + (static_cast<float>(y) + 0.5f) / kTemplatePixelsPerUnit) /
            kDoorsHeight;
        for (std::uint32_t x = 0; x < image.width; ++x, ++index) {
            std::uint32_t& rgba = image.pixels[index];
            const float cover = static_cast<float>(rgba >> 24) / 255.0f;
            const auto channel = [rgba](int shift) {
                return static_cast<float>((rgba >> shift) & 0xFF) / 255.0f;
            };

            Colour colour = {channel(0), channel(8), channel(16)};
            if (cover < 1) {
                const float across = (title_picture::kLeft +
                                      (static_cast<float>(x) + 0.5f) / kTemplatePixelsPerUnit) /
                                     kDoorsWidth;
                colour = mix(colourAt(behind, across, down), colour, cover);
            }

            rgba = packed({colour, 1});
        }
    }

    return image;
}

// ---- Drawing it ----

// A title picture's file covers the part of the doors' plane the artwork is
// designed for, whatever the player's screen.
static_assert(title_picture::kLeft == -kDesignReach &&
              title_picture::kWidth == kDoorsWidth + 2 * kDesignReach &&
              title_picture::kTop == kScreenMiddle - kAboveMiddle &&
              title_picture::kHeight == kAboveMiddle + kBelowMiddle);

// How far the artwork is carried on past its reach, mirrored, so that there is
// never black while the camera moves.
constexpr float kMirroredReach = 1800.0f;

// How long the artwork takes to appear once it is painted.
constexpr std::chrono::duration<float> kFadeIn{0.4f};

// A point before the division by its distance from the camera: x, y and
// depth are times w. In this form everything on a door is in proportion, so
// points beside the door can be worked out from its corners.
struct Unprojected {
    float x = 0;
    float y = 0;
    float depth = 0;
    float w = 0;
    float u = 0; // In the artwork, not the panel's texture.
    float v = 0;
};

Unprojected between(const Unprojected& a, const Unprojected& b, float amount) {
    return {std::lerp(a.x, b.x, amount),         std::lerp(a.y, b.y, amount),
            std::lerp(a.depth, b.depth, amount), std::lerp(a.w, b.w, amount),
            std::lerp(a.u, b.u, amount),         std::lerp(a.v, b.v, amount)};
}

// Where a door is, worked out from its top panel.
class DoorPlane {
  public:
    // Three of the panel's corners: at its top left, top right and bottom
    // left. Nothing if they are not all there, or the door is seen from
    // behind (from inside the lounge).
    static std::optional<DoorPlane> from(std::span<const Corner> corners) {
        const Corner* topLeft = find(corners, false, false);
        const Corner* topRight = find(corners, true, false);
        const Corner* bottomLeft = find(corners, false, true);
        if (topLeft == nullptr || topRight == nullptr || bottomLeft == nullptr) {
            return std::nullopt;
        }

        DoorPlane plane;
        plane.origin_ = unprojected(*topLeft);
        plane.across_ = perUnit(*topLeft, *topRight, topRight->u - topLeft->u);
        plane.down_ = perUnit(*topLeft, *bottomLeft, bottomLeft->v - topLeft->v);
        const float facing = (topRight->x - topLeft->x) * (bottomLeft->y - topLeft->y) -
                             (topRight->y - topLeft->y) * (bottomLeft->x - topLeft->x);

        const bool inFront = topLeft->w > 0 && topRight->w > 0 && bottomLeft->w > 0;
        if (!inFront || facing <= 0) {
            return std::nullopt;
        }

        return plane;
    }

    // A point on the plane: 0 to 1 across and down the panel, or beside it.
    Unprojected at(float across, float down) const {
        const auto sum = [across, down](float from, float perAcross, float perDown) {
            return from + perAcross * across + perDown * down;
        };
        return {sum(origin_.x, across_.x, down_.x), sum(origin_.y, across_.y, down_.y),
                sum(origin_.depth, across_.depth, down_.depth), sum(origin_.w, across_.w, down_.w)};
    }

  private:
    static const Corner* find(std::span<const Corner> corners, bool right, bool bottom) {
        for (const Corner& corner : corners) {
            if ((corner.u > 0.5f) == right && (corner.v > 0.5f) == bottom) {
                return &corner;
            }
        }

        return nullptr;
    }

    static Unprojected unprojected(const Corner& corner) {
        return {corner.x * corner.w, corner.y * corner.w, corner.depth * corner.w, corner.w};
    }

    static Unprojected perUnit(const Corner& from, const Corner& to, float units) {
        const Unprojected a = unprojected(from);
        const Unprojected b = unprojected(to);
        return {(b.x - a.x) / units, (b.y - a.y) / units, (b.depth - a.depth) / units,
                (b.w - a.w) / units};
    }

    Unprojected origin_;
    Unprojected across_;
    Unprojected down_;
};

// The part of a shape in front of the camera, for doors the camera is
// passing between.
std::vector<Unprojected> inFrontOfCamera(const std::vector<Unprojected>& shape) {
    constexpr float kNearest = 1.0f;
    std::vector<Unprojected> kept;
    for (std::size_t i = 0; i < shape.size(); ++i) {
        const Unprojected& a = shape[i];
        const Unprojected& b = shape[(i + 1) % shape.size()];
        if (a.w >= kNearest) {
            kept.push_back(a);
        }
        if ((a.w >= kNearest) != (b.w >= kNearest)) {
            kept.push_back(between(a, b, (kNearest - a.w) / (b.w - a.w)));
        }
    }
    return kept;
}

// How an image's transparent parts are stored.
enum class Alpha {
    kSeparate,   // The colours are whole.
    kMultiplied, // The colours are already multiplied by the alpha.
};

void drawArtwork(const DoorPlane& door, const Layout& layout, bool left,
                 const std::shared_ptr<const game_window::TextureImage>& image, Alpha alpha,
                 float opacity) {
    // The door reaches from its panel's edge at the doors' middle to its
    // outer side; the artwork from the middle to far beyond that side.
    const float inner = kMiddle;
    const float outer =
        left ? -layout.reach - kMirroredReach : kDoorsWidth + layout.reach + kMirroredReach;
    const float imageLeft = left ? -layout.reach : kMiddle;
    const float doorLeft = left ? 0 : kMiddle;
    constexpr float kPanelHeight = kDoorsHeight / 2;
    // Also mirrored above and below.
    const float highest = layout.top - 200.0f;
    const float lowest = layout.bottom + 200.0f;

    std::vector<Unprojected> shape;
    for (const Point p : {Point{inner, highest}, Point{outer, highest}, Point{outer, lowest},
                          Point{inner, lowest}}) {
        Unprojected corner = door.at((p.x - doorLeft) / kMiddle, p.y / kPanelHeight);
        corner.u = (p.x - imageLeft) / (kMiddle + layout.reach);
        corner.v = (p.y - layout.top) / (layout.bottom - layout.top);
        shape.push_back(corner);
    }
    shape = inFrontOfCamera(shape);

    std::vector<game_window::Vertex> triangles;
    const auto add = [&triangles, opacity](const Unprojected& corner) {
        game_window::Vertex vertex;
        vertex.rhw = 1 / corner.w;
        vertex.x = corner.x * vertex.rhw;
        vertex.y = corner.y * vertex.rhw;
        vertex.z = corner.depth * vertex.rhw;
        vertex.colour = (static_cast<std::uint32_t>(opacity * 255.0f + 0.5f) << 24) | 0x00FFFFFFu;
        vertex.texture[0] = {corner.u, corner.v, 0, 1};
        triangles.push_back(vertex);
    };

    for (std::size_t i = 1; i + 1 < shape.size(); ++i) {
        add(shape[0]);
        add(shape[i]);
        add(shape[i + 1]);
    }

    if (triangles.empty()) {
        return;
    }

    game_window::DrawSettings settings;
    settings.textures[0] = image;
    settings.sampling[0].addressU = game_window::TextureSampling::kMirror;
    settings.sampling[0].addressV = game_window::TextureSampling::kMirror;
    settings.states.blend = true;
    settings.sampling[0].mipFilter = game_window::TextureSampling::kLinear;

    // One, or source alpha.
    settings.states.blendSource = alpha == Alpha::kMultiplied ? 1 : 0x302;
    settings.states.blendDestination = 0x303; // One minus source alpha.

    // The doors are the nearest thing on the title screen, so the artwork
    // goes over all that is drawn. It writes its depth, so the smoke in the
    // lounge, drawn later, stays behind it.
    settings.states.depthTest = true;
    settings.states.depthFunction = 0x207; // Always.
    settings.states.alphaTest = true;
    settings.states.alphaFunction = 0x204; // Greater.
    settings.states.alphaReference = 0;
    game_window::drawTriangles(settings, std::move(triangles));
}

// The panels' textures seen so far, and the artwork made from them.
Images images;
Artwork artwork;
std::optional<std::chrono::steady_clock::time_point> firstShown;
// Whether the title screen was shown before the artwork was ready. Only then
// does it fade in.
bool shownWithout = false;

// The doors in the frame being drawn.
std::optional<DoorPlane> leftDoor;
std::optional<DoorPlane> rightDoor;

} // namespace

std::optional<Panel> panelWithHash(std::uint64_t contentHash) {
    constexpr std::array<std::uint64_t, kPanels> kHashes = {
        0xED65D2782A86D65Cull, 0xBFB14C2F3EF07618ull, 0x4A4C7AC14A8B1BD0ull, 0x8DBDB5C1760368F8ull};
    for (int panel = 0; panel < kPanels; ++panel) {
        if (kHashes[static_cast<std::size_t>(panel)] == contentHash) {
            return static_cast<Panel>(panel);
        }
    }
    return std::nullopt;
}

void prepare(const std::filesystem::path& gameData) {
    if (!game_window::titleFillerShown()) {
        return;
    }
    title_picture::current(); // Starts reading it.
    if (game_window::sceneStretch() == 1.0f) {
        return;
    }
    const Images panels = readPanels(gameData);
    if (!allFound(panels)) {
        retricky::core::logInfo("title", "The title picture was not found in the game's files; the "
                                         "artwork is painted once the title screen shows");
        return;
    }
    artwork = makeArtwork(panels);
}

void panelDrawn(Panel panel, const std::shared_ptr<const game_window::TextureImage>& image,
                std::span<const Corner> corners) {
    images[panel] = image;
    if (panel == kTopLeft) {
        leftDoor = DoorPlane::from(corners);
    } else if (panel == kTopRight) {
        rightDoor = DoorPlane::from(corners);
    }
}

bool saveTemplate(const std::filesystem::path& gameData, const std::filesystem::path& file) {
    const Images panels = readPanels(gameData);
    if (!allFound(panels)) {
        retricky::core::logError("title", "The title picture was not found in the game's files");
        return false;
    }

    game_window::TextureImage image = paintTemplate(panels);
    std::error_code ignored; // Saving says so if the folder is not there.
    std::filesystem::create_directories(file.parent_path(), ignored);
    const std::u8string path = file.u8string();
    const int width = static_cast<int>(image.width);
    SDL_Surface* surface =
        SDL_CreateSurfaceFrom(width, static_cast<int>(image.height), SDL_PIXELFORMAT_RGBA32,
                              image.pixels.data(), width * 4);
    const bool saved =
        surface != nullptr && SDL_SavePNG(surface, std::string(path.begin(), path.end()).c_str());
    SDL_DestroySurface(surface);

    if (!saved) {
        retricky::core::logError("title",
                                 std::string("Could not save the template: ") + SDL_GetError());
    }

    return saved;
}

void drawAroundDoors() {
    if (!leftDoor && !rightDoor) {
        return;
    }

    const auto drawBoth = [](const Layout& layout, const auto& left, const auto& right, Alpha alpha,
                             float opacity) {
        if (leftDoor) {
            drawArtwork(*leftDoor, layout, true, left, alpha, opacity);
        }

        if (rightDoor) {
            drawArtwork(*rightDoor, layout, false, right, alpha, opacity);
        }
    };

    // Nothing beside the doors shows at 4:3.
    if (game_window::sceneStretch() != 1.0f) {
        if (!artwork.started() && allFound(images)) {
            artwork = makeArtwork(images);
        }

        if (artwork.ready()) {
            const auto now = std::chrono::steady_clock::now();
            if (!firstShown) {
                firstShown = now;
            }

            const std::chrono::duration<float> shownFor = now - *firstShown;
            const float opacity = shownWithout ? std::min(shownFor / kFadeIn, 1.0f) : 1.0f;
            drawBoth(artwork.layout, artwork.left, artwork.right, Alpha::kSeparate, opacity);
        } else {
            shownWithout = true;
        }
    }

    // Over all of that, so it shows through where the picture is transparent.
    if (const std::optional<title_picture::Halves> picture = title_picture::current()) {
        drawBoth(Layout{}, picture->left, picture->right, Alpha::kMultiplied, 1.0f);
    }

    // Once a frame.
    leftDoor.reset();
    rightDoor.reset();
}

void startFrame() {
    leftDoor.reset();
    rightDoor.reset();
}

} // namespace title_filler
