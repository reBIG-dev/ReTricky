// See controller_pictures.h.

#include "controller_pictures.h"

#include "retricky/input/button_icons.h"

#include <array>
#include <atomic>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace controller_pictures {

namespace {

// ---- The Xbox's pictures on the sheets ----
// All places on a sheet are in the game's own pixels.

struct Item {
    const char* icon; // Its name in assets/icons.
    float x;
    float y;
    float width;
    float height;
    // Left empty at its right side, where the game shows some of this place as part of
    // the picture beside it. The Xbox's triggers slant away from there.
    float spare = 0;
};

// On hudgame.xsh and hudtrick.xsh.
constexpr std::array kRaceItems = {
    Item{"dpad", 6, 180, 43, 43},
    Item{"left_stick", 96, 180, 35, 36},
    Item{"right_stick", 55, 181, 35, 36},
    Item{"left_trigger", 137, 184, 21, 30, 2},
    Item{"right_trigger", 159, 184, 21, 30, 1},
    Item{"dpad_up", 181, 185, 32, 24},
    Item{"start", 236, 187, 18, 14},
    Item{"black", 220, 188, 14, 19},
    Item{"back", 194, 220, 18, 14},
    Item{"dpad_right", 141, 224, 24, 30},
    Item{"dpad_left", 167, 224, 24, 30},
    Item{"y", 5, 229, 20, 24},
    Item{"x", 31, 229, 20, 24},
    Item{"a", 56, 229, 20, 24},
    Item{"b", 80, 229, 20, 24},
    Item{"dpad_down", 106, 229, 32, 24},
    Item{"white", 196, 235, 14, 19},
};

// On fe_1.xsh and hud.xsh.
constexpr std::array kMenuItems = {
    Item{"dpad_left", 227, 0, 24, 30},
    Item{"white", 220, 31, 14, 19},
    Item{"back", 236, 31, 18, 15},
    Item{"black", 220, 51, 14, 18},
    Item{"start", 237, 50, 18, 15},
    Item{"dpad_right", 231, 70, 24, 31},
    Item{"dpad_down", 222, 102, 32, 25},
    Item{"dpad", 6, 173, 44, 45},
    Item{"dpad", 136, 174, 39, 40},
    Item{"left_stick", 96, 176, 35, 37},
    Item{"right_stick", 55, 177, 35, 37},
    Item{"dpad_up", 183, 188, 32, 25},
    Item{"y", 5, 229, 20, 24},
    Item{"x", 30, 229, 20, 24},
    Item{"a", 55, 229, 20, 24},
    Item{"b", 80, 229, 20, 24},
};

// Those on a sheet, except for the loading screens' sheets, which have none.
std::span<const Item> itemsOn(Sheet sheet) {
    switch (sheet) {
    case Sheet::kRace:
    case Sheet::kLesson:
        return kRaceItems;
    case Sheet::kTips:
    case Sheet::kMenus:
        return kMenuItems;
    default:
        return {};
    }
}

// Pictures stay this far from the edge of their place, so they do not bleed
// into what is beside them.
constexpr float kEdge = 1;

// The part of an item's place that a picture may fill.
Area roomFor(const Item& item) {
    return {item.x + kEdge, item.y + kEdge, item.x + item.width - kEdge - item.spare,
            item.y + item.height - kEdge};
}

// ---- The controllers ----

// Everything on a controller that a line or a mark can point to.
enum Part {
    kLeftTrigger,
    kRightTrigger,
    kLeftStick,
    kRightStick,
    kDpad,
    kDpadUp,
    kDpadDown,
    kDpadLeft,
    kDpadRight,
    kA,
    kB,
    kX,
    kY,
    kWhite,
    kBlack,
    kBack,
    kStart,
    kParts,
};

// A part by its middle and how far it reaches from there.
struct Spot {
    float x;
    float y;
    float radius;
};
using Spots = std::array<Spot, kParts>;

// The Xbox controller on hudtrick.xsh. The triggers are out of sight, so the
// game marks them with an arrow, whose middle this is.
constexpr Spots kXboxSpots = {{
    {21, 12, 0},
    {197, 12, 0},
    {40, 67, 0},
    {161, 113, 0},
    {58, 114, 0},
    {58, 98, 0},
    {58, 131, 0},
    {41, 114, 0},
    {75, 114, 0},
    {181, 85, 0},
    {183, 65, 0},
    {163.5f, 77, 0},
    {164, 56, 0},
    {173, 36.5f, 0},
    {190, 45, 0},
    {95.5f, 128, 0},
    {123.5f, 128, 0},
}};

// From the middle of an arrow to its tip, on the left. On the right it is the
// other way round.
constexpr Point kArrowTip = {9, 9};

struct Controller {
    const char* console; // As in ControllerProfile (retricky/settings/controls.h).
    // The size its picture was measured at. The picture itself can have any
    // size, as long as the controller fills it the same way.
    Point size;
    Spots spots;
    // Where, in the middle, the lines up from the texts below turn to Select
    // and Start. Only for linesToModern.
    float turnInTheMiddle = 0;
};

// The Xbox's own, for the screens with lines to its buttons, as it is on
// hudtrick.xsh. The game's lines are part of its pictures, but go to where the
// Xbox version had things.
constexpr Controller kXboxController = {"xbox",
                                        {219, 172},
                                        {{
                                            {29, 17, 0},
                                            {189, 17, 0},
                                            {40, 67, 12},
                                            {161, 113, 15},
                                            {58, 114, 20},
                                            {58, 98, 5},
                                            {58, 131, 5},
                                            {41, 114, 5},
                                            {75, 114, 5},
                                            {181, 85, 7},
                                            {183, 65, 7},
                                            {163.5f, 77, 7},
                                            {164, 56, 7},
                                            {173, 36.5f, 7},
                                            {190, 45, 6},
                                            {95.5f, 128, 6},
                                            {123.5f, 128, 6},
                                        }}};

// The GameCube's B is where the others have X, and its X where they have B; Z
// is the right bumper. It has no left bumper and no Select: they are given the
// places of L and Start, which are nearest.
constexpr std::array kControllers = {
    Controller{"ps2",
               {1024, 504},
               {{
                   {170, 25, 20},
                   {835, 25, 20},
                   {375, 405, 70},
                   {650, 405, 70},
                   {187, 292, 90},
                   {180, 235, 30},
                   {194, 338, 30},
                   {133, 288, 30},
                   {244, 292, 30},
                   {820, 362, 32},
                   {906, 297, 32},
                   {752, 295, 32},
                   {843, 220, 32},
                   {175, 90, 20},
                   {875, 90, 20},
                   {412, 264, 22},
                   {608, 264, 22},
               }}},
    Controller{"gamecube",
               {944, 664},
               {{
                   {153, 61, 20},
                   {783, 46, 20},
                   {179, 282, 70},
                   {619, 466, 68},
                   {316, 466, 60},
                   {316, 425, 20},
                   {316, 507, 20},
                   {275, 466, 20},
                   {357, 466, 20},
                   {758, 266, 56},
                   {863, 241, 34},
                   {650, 319, 34},
                   {734, 166, 46},
                   {153, 61, 20},
                   {845, 100, 8},
                   {470, 256, 22},
                   {470, 256, 22},
               }}},
    // These two were drawn for ReTricky (assets/icons/README.md).
    Controller{"xbox360",
               {1216, 900},
               {{
                   {338, 40, 0},
                   {878, 40, 0},
                   {268, 308, 88},
                   {768, 488, 88},
                   {448, 488, 90},
                   {448, 438, 24},
                   {448, 538, 24},
                   {398, 488, 24},
                   {498, 488, 24},
                   {948, 386, 38},
                   {1026, 308, 38},
                   {870, 308, 38},
                   {948, 230, 38},
                   {225, 108, 0},
                   {991, 108, 0},
                   {484, 290, 28},
                   {732, 290, 28},
               }},
               385},
    Controller{"switch",
               {1216, 900},
               {{
                   {276, 38, 0},
                   {940, 38, 0},
                   {298, 316, 84},
                   {768, 500, 84},
                   {448, 500, 92},
                   {448, 450, 24},
                   {448, 550, 24},
                   {398, 500, 24},
                   {498, 500, 24},
                   {918, 392, 37},
                   {1000, 316, 37},
                   {836, 316, 37},
                   {918, 240, 37},
                   {230, 92, 0},
                   {986, 92, 0},
                   {470, 208, 25},
                   {746, 208, 25},
               }},
               250},
};

const Controller* controllerOf(const std::string& console) {
    for (const Controller& controller : kControllers) {
        if (console == controller.console) {
            return &controller;
        }
    }
    return nullptr;
}

// ---- The controller's place on a sheet ----

// Where the game's texts are around the controller: a line runs from each to
// its button. The texts themselves are the game's.
struct TextEnds {
    Point leftTrigger;
    Point rightTrigger;
    Point leftStickUpDown;
    Point leftStickSideways;
    Point dpadSideways;
    Point dpadUpDown;
    Point y;
    Point black;
    Point b;
    Point a;
    Point x;
    Point rightStick;
    Point back;
    Point start;
};
constexpr TextEnds kConfigureTexts = {{0, 14},    {213, 13},  {0, 38},   {0, 82},   {0, 116},
                                      {0, 146},   {213, 32},  {213, 51}, {213, 68}, {213, 88},
                                      {213, 107}, {213, 135}, {96, 161}, {121, 161}};
constexpr TextEnds kLoadingTexts = {{43, 0},    {211, 0},   {0, 34},    {0, 87},   {0, 127},
                                    {0, 164},   {255, 27},  {255, 49},  {255, 70}, {255, 91},
                                    {255, 117}, {255, 151}, {112, 183}, {143, 183}};

// Where on a sheet the controller is.
struct Stage {
    Area sheetArea;  // All the game shows of it, lines included.
    Area controller; // The most the controller itself may fill.
    Area xbox;       // Where the Xbox's is, if there are lines.
    // How much wider than high the game shows a square of the sheet.
    float squareWidth;
    const TextEnds* texts; // Null without lines.
    bool glow;             // Light around the controller.
};
constexpr Stage kLessonStage = {{0, 0, 219, 172}, {5, 3, 213, 168}, {}, 1, nullptr, false};
constexpr Stage kConfigureStage = {
    {0, 0, 219, 172}, {17, 10, 201, 130}, {8.5f, 8.5f, 208, 167}, 0.9f, &kConfigureTexts, true};
constexpr Stage kLoadingStage = {
    {0, 0, 256, 190}, {24, 8, 231, 155}, {7, -0.5f, 247, 189}, 1, &kLoadingTexts, false};

const Stage* stageOf(Sheet sheet) {
    switch (sheet) {
    case Sheet::kLesson:
    case Sheet::kTips:
        return &kLessonStage;
    case Sheet::kMenus:
        return &kConfigureStage;
    case Sheet::kLoading:
        return &kLoadingStage;
    default:
        return nullptr;
    }
}

// Where a controller goes: as large as fits, in the middle.
Area placeOf(const Controller& controller, const Stage& stage) {
    if (&controller == &kXboxController) {
        return stage.xbox;
    }
    const float shape = controller.size.x / controller.size.y / stage.squareWidth;
    const float width = std::min(stage.controller.width(), stage.controller.height() * shape);
    const float height = width / shape;
    const Point middle = stage.controller.middle();
    return {middle.x - width / 2, middle.y - height / 2, middle.x + width / 2,
            middle.y + height / 2};
}

Spot spotIn(const Area& place, const Controller& controller, Part part) {
    const Spot& spot = controller.spots[part];
    return {place.left + spot.x / controller.size.x * place.width(),
            place.top + spot.y / controller.size.y * place.height(),
            spot.radius / controller.size.x * place.width()};
}

// ---- The lines from the texts to the buttons ----

using Line = std::vector<Point>;

Point rightOf(const Spot& spot) {
    return {spot.x + spot.radius, spot.y};
}
Point leftOf(const Spot& spot) {
    return {spot.x - spot.radius, spot.y};
}
Point below(const Spot& spot) {
    return {spot.x, spot.y + spot.radius};
}
Point above(const Spot& spot) {
    return {spot.x, spot.y - spot.radius};
}
Point middleOf(const Spot& spot) {
    return {spot.x, spot.y};
}

// Level from the text until it is under or over the button, then straight to
// it.
Line roundTheCorner(const Point& text, const Point& button) {
    return {text, {button.x, text.y}, button};
}

std::vector<Line> linesToXbox(const TextEnds& texts, const Controller& controller,
                              const Area& place) {
    const auto at = [&](Part part) { return spotIn(place, controller, part); };

    // White and black grab, and Y is the modifier (see shoulder_grabs.h). B has no
    // text. The line to Y goes between black and B.
    const Spot white = at(kWhite);
    const Spot black = at(kBlack);
    const Spot b = at(kB);
    const Spot y = at(kY);
    const float betweenBlackAndB = (below(black).y + above(b).y) / 2;
    return {
        {texts.leftTrigger, middleOf(at(kLeftTrigger))},
        {texts.rightTrigger, middleOf(at(kRightTrigger))},
        roundTheCorner(texts.leftStickUpDown, above(at(kLeftStick))),
        roundTheCorner(texts.leftStickSideways, below(at(kLeftStick))),
        {texts.dpadSideways, leftOf(at(kDpadLeft))},
        roundTheCorner(texts.dpadUpDown, below(at(kDpadDown))),
        roundTheCorner(texts.y, above(black)),
        roundTheCorner(texts.y, above(white)),
        {texts.black, {rightOf(b).x, betweenBlackAndB}, {rightOf(y).x, betweenBlackAndB}},
        {texts.a, rightOf(at(kA))},
        roundTheCorner(texts.x, below(at(kX))),
        {texts.rightStick, rightOf(at(kRightStick))},
        {texts.back, below(at(kBack))},
        {texts.start, below(at(kStart))},
    };
}

std::vector<Line> linesToPs2(const TextEnds& texts, const Controller& controller,
                             const Area& place) {
    const auto at = [&](Part part) { return spotIn(place, controller, part); };

    // The left stick is beyond the D-pad, so both of its texts share a line
    // that goes over it. R1 grabs, Triangle is the modifier and Circle has no
    // text (see shoulder_grabs.h).
    const float besideController = place.left / 2;
    const Spot triangle = at(kY);
    const float pastCircle = rightOf(at(kB)).x + 6;
    return {
        {texts.leftTrigger, middleOf(at(kLeftTrigger))},
        {texts.leftTrigger, middleOf(at(kWhite))},
        {texts.rightTrigger, middleOf(at(kRightTrigger))},
        roundTheCorner(texts.leftStickUpDown, above(at(kLeftStick))),
        {texts.leftStickSideways,
         {besideController, texts.leftStickSideways.y},
         {besideController, texts.leftStickUpDown.y}},
        {texts.dpadSideways, leftOf(at(kDpadLeft))},
        roundTheCorner(texts.dpadUpDown, below(at(kDpadDown))),
        {texts.y, middleOf(at(kBlack))},
        {texts.black, {pastCircle, texts.black.y}, {pastCircle, triangle.y}, rightOf(triangle)},
        {texts.a, rightOf(at(kA))},
        roundTheCorner(texts.x, below(at(kX))),
        {texts.rightStick, rightOf(at(kRightStick))},
        {texts.back, below(at(kBack))},
        {texts.start, below(at(kStart))},
    };
}

std::vector<Line> linesToGameCube(const TextEnds& texts, const Controller& controller,
                                  const Area& place) {
    const auto at = [&](Part part) { return spotIn(place, controller, part); };

    // Z grabs, Y is the modifier, B boosts and X has no text (see
    // shoulder_grabs.h). There is no button for the text of Select.
    const Spot a = at(kA);
    const Spot b = at(kX);
    const Spot y = at(kY);
    const Spot stick = at(kRightStick);
    return {
        {texts.leftTrigger, middleOf(at(kLeftTrigger))},
        {texts.rightTrigger, middleOf(at(kRightTrigger))},
        roundTheCorner(texts.leftStickUpDown, above(at(kLeftStick))),
        {texts.leftStickSideways, leftOf(at(kLeftStick))},
        {texts.dpadSideways, leftOf(at(kDpadLeft))},
        roundTheCorner(texts.dpadUpDown, below(at(kDpadDown))),
        {texts.y, middleOf(at(kBlack))},
        {texts.black, {(rightOf(y).x + texts.black.x) / 2, texts.black.y}, rightOf(y)},
        roundTheCorner(texts.a, {a.x + a.radius / 2, a.y + a.radius * 0.8f}),
        {texts.x, {a.x, texts.x.y}, {b.x + b.radius / 2, b.y + b.radius}},
        {texts.rightStick, {stick.x + stick.radius * 0.7f, stick.y + stick.radius * 0.7f}},
        {texts.start, below(at(kStart))},
    };
}

// For the Xbox 360's and the Switch's, which have everything in the same places.
std::vector<Line> linesToModern(const TextEnds& texts, const Controller& controller,
                                const Area& place) {
    const auto at = [&](Part part) { return spotIn(place, controller, part); };

    // Both bumpers grab, the top one of the four buttons is the modifier and the
    // left one boosts. The one on the right has no text (see shoulder_grabs.h).
    const Spot bottom = at(kA);
    const Spot left = at(kX);
    const Spot stick = at(kRightStick);
    const Spot back = at(kBack);
    const Spot start = at(kStart);

    // The line to the left button comes up between the bottom one and the stick.
    const float besideStick = (rightOf(stick).x + leftOf(bottom).x) / 2;

    // Those to Select and Start come up between the D-pad and the stick.
    const float besideDpad = rightOf(at(kDpad)).x;
    const float gap = leftOf(stick).x - besideDpad;
    const float turn = place.top + controller.turnInTheMiddle / controller.size.y * place.height();
    return {
        {texts.leftTrigger, middleOf(at(kLeftTrigger))},
        {texts.leftTrigger, middleOf(at(kWhite))},
        {texts.rightTrigger, middleOf(at(kRightTrigger))},
        {texts.y, middleOf(at(kBlack))},
        roundTheCorner(texts.leftStickUpDown, above(at(kLeftStick))),
        {texts.leftStickSideways, leftOf(at(kLeftStick))},
        {texts.dpadSideways, leftOf(at(kDpad))},
        roundTheCorner(texts.dpadUpDown, below(at(kDpad))),
        {texts.black, rightOf(at(kY))},
        roundTheCorner(texts.a, {bottom.x + bottom.radius / 2, below(bottom).y}),
        {texts.x,
         {besideStick, texts.x.y},
         {besideStick, bottom.y},
         {left.x + left.radius / 2, below(left).y}},
        roundTheCorner(texts.rightStick, below(stick)),
        {texts.back,
         {besideDpad + gap * 0.3f, texts.back.y - 10},
         {besideDpad + gap * 0.3f, turn},
         {back.x + back.radius * 0.8f, back.y + back.radius * 0.6f}},
        {texts.start,
         {besideDpad + gap * 0.7f, texts.start.y - 10},
         {besideDpad + gap * 0.7f, turn},
         {start.x - start.radius * 0.8f, start.y + start.radius * 0.6f}},
    };
}

// The line with its corners rounded, as short straight pieces.
Line withRoundCorners(const Line& line, float radius) {
    constexpr int kPieces = 6;
    Line result = {line.front()};
    for (std::size_t i = 1; i + 1 < line.size(); ++i) {
        const Point corner = line[i];
        const auto towards = [&](const Point& other) {
            const float length = std::hypot(other.x - corner.x, other.y - corner.y);
            const float part = length > 0 ? std::min(radius / length, 0.5f) : 0;
            return Point{corner.x + (other.x - corner.x) * part,
                         corner.y + (other.y - corner.y) * part};
        };

        const Point from = towards(line[i - 1]);
        const Point to = towards(line[i + 1]);
        for (int piece = 0; piece <= kPieces; ++piece) {
            const float t = static_cast<float>(piece) / kPieces;
            const auto curve = [t](float a, float b, float c) {
                return (1 - t) * (1 - t) * a + 2 * t * (1 - t) * b + t * t * c;
            };

            result.push_back({curve(from.x, corner.x, to.x), curve(from.y, corner.y, to.y)});
        }
    }

    result.push_back(line.back());
    return result;
}

// ---- Drawing ----

// A colour whose red, green and blue are already multiplied by its alpha, so
// see-through edges mix without dark rims. All 0 to 1.
struct Colour {
    float red = 0;
    float green = 0;
    float blue = 0;
    float alpha = 0;

    Colour operator*(float factor) const {
        return {red * factor, green * factor, blue * factor, alpha * factor};
    }
    Colour operator+(const Colour& other) const {
        return {red + other.red, green + other.green, blue + other.blue, alpha + other.alpha};
    }
};
constexpr Colour kWhiteColour = {1, 1, 1, 1};
// Around white lines, so that they can be seen on a white controller.
constexpr Colour kLineEdge = {0, 0, 0, 0.75f};

struct Canvas {
    int width = 0;
    int height = 0;
    float scale = 1; // How many pixels one of the game's is wide and high here.
    std::vector<Colour> pixels;

    Canvas(int newWidth, int newHeight)
        : width(newWidth), height(newHeight),
          pixels(static_cast<std::size_t>(newWidth) * static_cast<std::size_t>(newHeight)) {}

    Colour& at(int x, int y) {
        return pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                      static_cast<std::size_t>(x)];
    }

    const Colour& at(int x, int y) const {
        return const_cast<Canvas*>(this)->at(x, y);
    }

    Colour* line(int y) {
        return pixels.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
    }

    const Colour* line(int y) const {
        return const_cast<Canvas*>(this)->line(y);
    }

    // Puts a colour on top of a pixel, if it is on the canvas.
    void put(int x, int y, const Colour& colour) {
        if (x >= 0 && y >= 0 && x < width && y < height) {
            at(x, y) = colour + at(x, y) * (1 - colour.alpha);
        }
    }
};

Canvas fromPixels(std::span<const std::uint32_t> pixels, int width, int height) {
    Canvas canvas(width, height);
    for (std::size_t i = 0; i < canvas.pixels.size() && i < pixels.size(); ++i) {
        const auto channel = [&](int shift) {
            return static_cast<float>(pixels[i] >> shift & 0xFF) / 255;
        };
        const float alpha = channel(24);
        canvas.pixels[i] = {channel(0) * alpha, channel(8) * alpha, channel(16) * alpha, alpha};
    }
    return canvas;
}

std::vector<std::uint32_t> toPixels(const Canvas& canvas) {
    std::vector<std::uint32_t> pixels(canvas.pixels.size());
    const auto byte = [](float value) {
        return static_cast<std::uint32_t>(std::clamp(value, 0.0f, 1.0f) * 255 + 0.5f);
    };
    for (std::size_t i = 0; i < pixels.size(); ++i) {
        const Colour& colour = canvas.pixels[i];
        if (colour.alpha > 0) {
            pixels[i] = byte(colour.red / colour.alpha) | byte(colour.green / colour.alpha) << 8 |
                        byte(colour.blue / colour.alpha) << 16 | byte(colour.alpha) << 24;
        }
    }
    return pixels;
}

Canvas fromSurface(const SDL_Surface& surface) { // Always SDL_PIXELFORMAT_RGBA32.
    std::vector<std::uint32_t> pixels;
    for (int y = 0; y < surface.h; ++y) {
        const auto* line = reinterpret_cast<const std::uint32_t*>(
            static_cast<const std::uint8_t*>(surface.pixels) + y * surface.pitch);
        pixels.insert(pixels.end(), line, line + surface.w);
    }
    return fromPixels(pixels, surface.w, surface.h);
}

// How much of an old pixel (or a whole line of them) goes into a new one.
struct Share {
    int from;
    float part;
};

// For each new pixel along one side of a picture, what it is mixed from: the
// old ones around its place, more of them when the picture gets smaller.
std::vector<std::vector<Share>> sharesFor(int oldSize, int newSize) {
    std::vector<std::vector<Share>> result(static_cast<std::size_t>(newSize));
    const float step = static_cast<float>(oldSize) / static_cast<float>(newSize);
    const float reach = std::max(1.0f, step);
    for (int i = 0; i < newSize; ++i) {
        std::vector<Share>& shares = result[static_cast<std::size_t>(i)];
        const float middle = (static_cast<float>(i) + 0.5f) * step - 0.5f;
        const int first = static_cast<int>(std::ceil(middle - reach));
        const int last = static_cast<int>(std::floor(middle + reach));
        float total = 0;
        for (int from = first; from <= last; ++from) {
            const float part = 1 - std::abs(static_cast<float>(from) - middle) / reach;
            if (part > 0) {
                shares.push_back({std::clamp(from, 0, oldSize - 1), part});
                total += part;
            }
        }

        for (Share& share : shares) {
            share.part /= total;
        }
    }

    return result;
}

// A picture at another size, smoothly. Goes along the lines, never down the
// columns: pixels beside each other are beside each other in memory, and with
// millions of them that makes it many times faster.
Canvas resized(const Canvas& picture, int width, int height) {
    Canvas wider(width, picture.height);
    const std::vector<std::vector<Share>> across = sharesFor(picture.width, width);
    for (int y = 0; y < picture.height; ++y) {
        const Colour* from = picture.line(y);
        Colour* to = wider.line(y);
        for (const std::vector<Share>& shares : across) {
            Colour mixed;
            for (const Share& share : shares) {
                mixed = mixed + from[share.from] * share.part;
            }
            *to++ = mixed;
        }
    }

    Canvas result(width, height);
    const std::vector<std::vector<Share>> down = sharesFor(picture.height, height);
    for (int y = 0; y < height; ++y) {
        Colour* to = result.line(y);
        for (const Share& share : down[static_cast<std::size_t>(y)]) {
            const Colour* from = wider.line(share.from);
            for (int x = 0; x < width; ++x) {
                to[x] = to[x] + from[x] * share.part;
            }
        }
    }
    return result;
}

// Draws a picture to fill an area of the canvas, in its pixels.
void drawPicture(Canvas& canvas, const Canvas& picture, const Area& area) {
    const int left = static_cast<int>(std::lround(area.left));
    const int top = static_cast<int>(std::lround(area.top));
    const int width = std::max(1, static_cast<int>(std::lround(area.width())));
    const int height = std::max(1, static_cast<int>(std::lround(area.height())));
    const Canvas fitting = resized(picture, width, height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            canvas.put(left + x, top + y, fitting.at(x, y));
        }
    }
}

void clear(Canvas& canvas, const Area& area) {
    for (int y = static_cast<int>(area.top); y < static_cast<int>(area.bottom); ++y) {
        for (int x = static_cast<int>(area.left); x < static_cast<int>(area.right); ++x) {
            if (x < canvas.width && y < canvas.height) {
                canvas.at(x, y) = {};
            }
        }
    }
}

// The distance to a straight piece of a line, times itself.
float squaredDistanceTo(const Point& point, const Point& from, const Point& to) {
    const Point along = {to.x - from.x, to.y - from.y};
    const float length = along.x * along.x + along.y * along.y;
    const float part =
        length > 0
            ? std::clamp(((point.x - from.x) * along.x + (point.y - from.y) * along.y) / length,
                         0.0f, 1.0f)
            : 0;
    const Point away = {point.x - from.x - along.x * part, point.y - from.y - along.y * part};
    return away.x * away.x + away.y * away.y;
}

void drawLine(Canvas& canvas, const Line& line, float width, const Colour& colour = kWhiteColour) {
    Area area;
    for (const Point& point : line) {
        area.add(point.x - width, point.y - width);
        area.add(point.x + width, point.y + width);
    }

    for (int y = static_cast<int>(area.top); y <= static_cast<int>(area.bottom); ++y) {
        for (int x = static_cast<int>(area.left); x <= static_cast<int>(area.right); ++x) {
            const Point pixel = {static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f};
            float squared = std::numeric_limits<float>::max();
            for (std::size_t i = 0; i + 1 < line.size(); ++i) {
                squared = std::min(squared, squaredDistanceTo(pixel, line[i], line[i + 1]));
            }

            const float covered = std::clamp(width / 2 + 0.5f - std::sqrt(squared), 0.0f, 1.0f);
            if (covered > 0) {
                canvas.put(x, y, colour * covered);
            }
        }
    }
}

// White light around a picture: its shape, blurred by making it tiny.
void drawGlow(Canvas& canvas, const Canvas& picture, const Area& area) {
    constexpr int kTinySize = 24;
    constexpr int kRim = 4; // Empty, for the light to spread into.
    constexpr float kStrength = 1.6f;

    const Canvas tiny = resized(picture, kTinySize, kTinySize);
    Canvas light(kTinySize + 2 * kRim, kTinySize + 2 * kRim);
    for (int y = 0; y < light.height; ++y) {
        for (int x = 0; x < light.width; ++x) {
            float sum = 0;
            for (int fromY = y - kRim - 1; fromY <= y - kRim + 1; ++fromY) {
                for (int fromX = x - kRim - 1; fromX <= x - kRim + 1; ++fromX) {
                    if (fromX >= 0 && fromY >= 0 && fromX < kTinySize && fromY < kTinySize) {
                        sum += tiny.at(fromX, fromY).alpha;
                    }
                }
            }

            light.at(x, y) = kWhiteColour * std::min(1.0f, sum / 9 * kStrength);
        }
    }

    const Point rim = {area.width() * kRim / kTinySize, area.height() * kRim / kTinySize};
    drawPicture(canvas, light,
                {area.left - rim.x, area.top - rim.y, area.right + rim.x, area.bottom + rim.y});
}

// An area of the sheet, given in the game's pixels, in those of the canvas.
Area enlarged(const Area& area, const Canvas& canvas) {
    return {area.left * canvas.scale, area.top * canvas.scale, area.right * canvas.scale,
            area.bottom * canvas.scale};
}

// Puts a button's picture in place of the Xbox's.
void replaceItem(Canvas& canvas, const Item& item, const Canvas& picture) {
    clear(canvas, enlarged({item.x, item.y, item.x + item.width, item.y + item.height}, canvas));
    // As large as fits.
    const Area room = enlarged(roomFor(item), canvas);
    const auto pictureWidth = static_cast<float>(picture.width);
    const auto pictureHeight = static_cast<float>(picture.height);
    const float scale = std::min(room.width() / pictureWidth, room.height() / pictureHeight);
    const Point middle = room.middle();
    drawPicture(canvas, picture,
                {middle.x - pictureWidth * scale / 2, middle.y - pictureHeight * scale / 2,
                 middle.x + pictureWidth * scale / 2, middle.y + pictureHeight * scale / 2});
}

void replaceController(Canvas& canvas, const Stage& stage, const Controller& controller,
                       const Canvas& picture) {
    constexpr float kLineWidth = 2; // As the game's own.
    constexpr float kCornerRadius = 8;
    clear(canvas, enlarged(stage.sheetArea, canvas));

    const Area place = placeOf(controller, stage);
    if (stage.glow) {
        drawGlow(canvas, picture, enlarged(place, canvas));
    }

    drawPicture(canvas, picture, enlarged(place, canvas));
    if (stage.texts == nullptr) {
        return;
    }

    const std::string_view console = controller.console;
    const auto linesTo = console == "ps2"        ? linesToPs2
                         : console == "gamecube" ? linesToGameCube
                         : console == "xbox"     ? linesToXbox
                                                 : linesToModern;

    std::vector<Line> lines = linesTo(*stage.texts, controller, place);
    for (Line& line : lines) {
        line = withRoundCorners(line, kCornerRadius);
        for (Point& point : line) {
            point.x *= canvas.scale;
            point.y *= canvas.scale;
        }
    }

    const float lineWidth = kLineWidth * canvas.scale;
    if (linesTo == linesToModern) {
        for (const Line& line : lines) {
            drawLine(canvas, line, lineWidth * 1.8f, kLineEdge);
        }
    }

    for (const Line& line : lines) {
        drawLine(canvas, line, lineWidth);
    }
}

// Where the Xbox's controller is on its Basic Controls screen.
constexpr Area kBasicControlsPlace = {97.5f, 194, 272.5f, 377.5f};

void drawLinesOnBasicControls(Canvas& canvas, std::vector<Line> lines, bool withEdge) {
    const float lineWidth = 3 * canvas.scale; // As the game's own.
    for (Line& line : lines) {
        for (Point& point : line) {
            point.x *= canvas.scale;
            point.y *= canvas.scale;
        }
        if (withEdge) {
            drawLine(canvas, line, lineWidth * 1.6f, kLineEdge);
        }
    }
    for (const Line& line : lines) {
        drawLine(canvas, line, lineWidth);
    }
}

// Moves the lines on the Xbox's Basic Controls screen to where things are now. The
// controller goes over the game's own, which has the old lines on it.
void changeBasicControls(Canvas& canvas, const Canvas& controller) {
    // The game's lines where they go over the controller, except those for the
    // grab on Y and for boosting on B. These lead to white and black, and to X.
    const std::vector<Line> lines = {
        {{205, 170}, {214, 197}, {232, 227}},
        {{205, 170}, {214, 197}, {240, 214}, {250, 235}},
        {{287, 263}, {270, 263}, {262, 274.5f}, {235, 274.5f}},
        {{287, 286}, {248, 286}},
        {{103, 264}, {119, 264}},
        {{103, 315.5f}, {128, 315.5f}},
        {{144, 370}, {144, 336}},
        {{227, 370}, {227, 326}},
    };

    drawPicture(canvas, controller, enlarged(kBasicControlsPlace, canvas));
    drawLinesOnBasicControls(canvas, lines, false);
}

// Fills pixels with a mix of the nearest ones to the left, right, top and bottom that
// are not among them; the nearer, the more of it.
void fillFromTheSides(Canvas& screen, const std::vector<Point>& pixels) {
    const Canvas before = screen;
    std::vector<bool> isHidden(screen.pixels.size());
    const auto indexOf = [&](int x, int y) {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(screen.width) +
               static_cast<std::size_t>(x);
    };

    for (const Point& pixel : pixels) {
        isHidden[indexOf(static_cast<int>(pixel.x), static_cast<int>(pixel.y))] = true;
    }

    for (const Point& pixel : pixels) {
        const int x = static_cast<int>(pixel.x);
        const int y = static_cast<int>(pixel.y);
        Colour mixed;

        float total = 0;
        for (const auto& [right, down] : {std::pair{-1, 0}, {1, 0}, {0, -1}, {0, 1}}) {
            int away = 1;
            while (isHidden[indexOf(x + right * away, y + down * away)]) {
                ++away;
            }

            const float part = 1 / static_cast<float>(away);
            mixed = mixed + before.at(x + right * away, y + down * away) * part;
            total += part;
        }

        screen.at(x, y) = mixed * (1 / total);
    }
}

// Whether something on the Basic Controls screen is a text or its shadow: lighter or
// darker than everything behind them.
bool isText(const Colour& colour) {
    const float brightness = (colour.red + colour.green + colour.blue) / 3;
    return brightness < 0.55f || brightness > 0.75f;
}

// Paints over the Xbox's controller on its Basic Controls screen, in the game's
// size, with the colours around it running into each other. Another controller
// goes there, so little of this is seen.
void eraseController(Canvas& screen, const Canvas& xboxPicture) {
    constexpr int kShadow = 14; // How far the shadow around it reaches.
    constexpr Area kBetweenTexts = {100, 173, 289, 375};
    constexpr Area kWithTexts = {20, 140, 352, 395};
    constexpr float kLineReach = 5; // With the shadow under a line.
    constexpr int kRounds = 400;
    const std::vector<Line> lines = {
        {{158, 168}, {141, 198}}, {{204, 168}, {226, 240}},    {{212, 168}, {231, 198}},
        {{248, 263}, {287, 263}}, {{248, 286}, {287, 286}},    {{103, 264}, {119, 264}},
        {{103, 316}, {128, 316}}, {{144, 336}, {144, 370.5f}}, {{227, 326}, {227, 370.5f}},
        {{158, 168}, {212, 168}},
    };

    Canvas controller(screen.width, screen.height);
    drawPicture(controller, xboxPicture, kBasicControlsPlace);
    std::vector<Point> hidden;
    std::vector<Point> texts;
    for (int y = static_cast<int>(kWithTexts.top); y < static_cast<int>(kWithTexts.bottom); ++y) {
        for (int x = static_cast<int>(kWithTexts.left); x < static_cast<int>(kWithTexts.right);
             ++x) {
            const Point pixel = {static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f};
            const bool isBetweenTexts =
                pixel.x > kBetweenTexts.left && pixel.x < kBetweenTexts.right &&
                pixel.y > kBetweenTexts.top - 9 && pixel.y < kBetweenTexts.bottom;
            bool isHidden = std::ranges::any_of(lines, [&](const Line& line) {
                return squaredDistanceTo(pixel, line[0], line[1]) < kLineReach * kLineReach;
            });

            isHidden = isHidden && isBetweenTexts;
            const bool isUnderGrabs = isBetweenTexts && pixel.y > kBetweenTexts.top;
            for (int down = -kShadow; down <= kShadow && !isHidden && isUnderGrabs;
                 down += kShadow / 2) {
                for (int right = -kShadow; right <= kShadow; right += kShadow / 2) {
                    isHidden |= controller.at(x + right, y + down).alpha > 0;
                }
            }

            if (isHidden) {
                hidden.push_back({static_cast<float>(x), static_cast<float>(y)});
            } else if (isText(screen.at(x, y))) {
                texts.push_back({static_cast<float>(x), static_cast<float>(y)});
            }
        }
    }

    // The texts are painted over too and put back at the end, so that their colours do
    // not run into the hole.
    const Canvas before = screen;
    hidden.insert(hidden.end(), texts.begin(), texts.end());
    fillFromTheSides(screen, hidden);

    for (int round = 0; round < kRounds; ++round) {
        for (const Point& pixel : hidden) {
            const int x = static_cast<int>(pixel.x);
            const int y = static_cast<int>(pixel.y);
            screen.at(x, y) = (screen.at(x - 1, y) + screen.at(x + 1, y) + screen.at(x, y - 1) +
                               screen.at(x, y + 1)) *
                              0.25f;
        }
    }

    for (const Point& pixel : texts) {
        const int x = static_cast<int>(pixel.x);
        const int y = static_cast<int>(pixel.y);
        screen.at(x, y) = before.at(x, y);
    }
}

// Finds a point beside the middle of a button on that screen, so many times its
// radius to the right and down.
struct PlaceOnBasicControls {
    const Controller& controller;
    Area place;

    Point operator()(Part part, float right, float down) const {
        const Spot& spot = controller.spots[part];
        return {place.left + (spot.x + right * spot.radius) / controller.size.x * place.width(),
                place.top + (spot.y + down * spot.radius) / controller.size.y * place.height()};
    }
};

// The lines that differ between the controllers: for grabs, to the button that boosts
// and the one that jumps, and for the left stick. The texts are "BOOST" and "JUMP" on
// the right and "TURNING" on the left.
constexpr Point kBoostText = {287, 263};
constexpr Point kJumpText = {287, 286};
constexpr Point kTurningText = {103, 264};

// Under the text "GRABS".
constexpr Point kGrabsLeft = {158, 168};
constexpr Point kGrabsRight = {212, 168};

std::vector<Line> buttonLinesOnPs2(const PlaceOnBasicControls& beside) {
    // Over Triangle to Square, and round Circle to Cross. The left stick is beyond the
    // D-pad, and the line to it passes Select on the left.
    const float pastCircle = beside(kB, 2.6f, 0).x;
    const Point cross = beside(kA, 1, 0);
    return {
        roundTheCorner(kBoostText, beside(kX, 0, -1)),
        {kJumpText, {pastCircle, kJumpText.y}, {pastCircle, cross.y}, cross},
        roundTheCorner(kTurningText, beside(kLeftStick, -0.5f, -0.87f)),
        // Level from the text, then down to all four: L1 and R1 on the outside.
        {kGrabsLeft, kGrabsRight},
        roundTheCorner(kGrabsLeft, beside(kWhite, -1.25f, 0)),
        roundTheCorner(kGrabsLeft, beside(kLeftTrigger, 1, 0)),
        roundTheCorner(kGrabsRight, beside(kBlack, 0, 0)),
        roundTheCorner(kGrabsRight, beside(kRightTrigger, 0, 0)),
    };
}

std::vector<Line> buttonLinesOnGameCube(const PlaceOnBasicControls& beside) {
    // To B over the top of X, then between Y and A.
    return {
        {kBoostText, beside(kB, 1.2f, -2.1f), beside(kB, -0.4f, -2.1f), beside(kA, 0.45f, -1.1f),
         beside(kA, -0.55f, -1.05f), beside(kA, -1, -0.5f), beside(kX, 0.6f, -0.8f)},
        {kJumpText, beside(kA, 0.9f, 0.45f)},
        {kTurningText, beside(kLeftStick, -1, 0)},
        // To L, R and Z, beside the letters on them.
        {kGrabsLeft, kGrabsRight},
        roundTheCorner(kGrabsLeft, beside(kLeftTrigger, 1.1f, -1.3f)),
        roundTheCorner(kGrabsRight, beside(kRightTrigger, -0.9f, -0.6f)),
        roundTheCorner(kGrabsRight, beside(kBlack, 0, 0)),
    };
}

// The Xbox 360's and the Switch's.
std::vector<Line> buttonLinesOnModern(const PlaceOnBasicControls& beside) {
    // To the left one of the four buttons, between the bottom and the right one.
    const Point betweenButtons = beside(kB, 0.1f, 2.35f);
    return {
        {kBoostText,
         {268, kBoostText.y},
         {258, betweenButtons.y},
         betweenButtons,
         beside(kY, 0, 2.1f),
         beside(kX, 1, 0)},
        {kJumpText, {beside(kA, 1.2f, 0).x, kJumpText.y}, beside(kA, 0.6f, 0.8f)},
        {kTurningText, beside(kLeftStick, -1, 0)},
        {kGrabsLeft, kGrabsRight},
        {kGrabsLeft, beside(kLeftTrigger, 0, 0)},
        {kGrabsLeft, beside(kWhite, 0, 0)},
        {kGrabsRight, beside(kRightTrigger, 0, 0)},
        {kGrabsRight, beside(kBlack, 0, 0)},
    };
}

// Puts another controller on that screen, once the Xbox's is gone from it.
void drawBasicControls(Canvas& canvas, const Controller& controller, const Canvas& picture) {
    const std::string_view console = controller.console;
    // As wide as fits between the texts. The GameCube's is higher for its width.
    const float width = console == "gamecube" ? 160.0f : 178.0f;
    constexpr float kSquareWidth = 0.75f; // The screen is stored square and shown 4:3.
    const float height = width * controller.size.y / controller.size.x / kSquareWidth;
    const Point middle = kBasicControlsPlace.middle();
    const Area place = {middle.x - width / 2, middle.y - height / 2, middle.x + width / 2,
                        middle.y + height / 2};
    drawPicture(canvas, picture, enlarged(place, canvas));

    const PlaceOnBasicControls beside = {controller, place};
    std::vector<Line> lines = console == "ps2"        ? buttonLinesOnPs2(beside)
                              : console == "gamecube" ? buttonLinesOnGameCube(beside)
                                                      : buttonLinesOnModern(beside);
    const Point stick = beside(kRightStick, 0, 1);
    // The PS2's and the GameCube's D-pad are measured by their arrows.
    const bool byArrows = console == "ps2" || console == "gamecube";
    const Point dpadLeft = byArrows ? beside(kDpadLeft, -1, 0) : beside(kDpad, -1, 0);
    const Point dpadBottom = byArrows ? beside(kDpadDown, 0, 1) : beside(kDpad, 0, 1);
    const std::vector<Line> sameForAll = {
        {{103, 315.5f}, dpadLeft},
        {{144, 370}, {dpadBottom.x, 350}, dpadBottom},
        {{227, 370}, {stick.x, 350}, stick},
    };
    lines.insert(lines.end(), sameForAll.begin(), sameForAll.end());
    drawLinesOnBasicControls(canvas, lines, true);
}

// ---- What is chosen ----

struct Size {
    float width;
    float height;
};

std::mutex mutex; // For the next three.
std::unique_ptr<retricky::input::ButtonIcons> icons;
std::string chosenProfile = "xbox";
std::map<std::string, Size, std::less<>> pictureSizes; // Of the profile's own buttons.

std::atomic<std::uint32_t> choices = 0;
std::atomic<bool> chosenHasPictures = false;
// Null for the game's own pictures: there are no others.
std::atomic<const Controller*> chosenController = nullptr;

// The chosen profile's own picture, if it has it.
std::optional<Canvas> ownPicture(const std::string& name) {
    const std::lock_guard lock(mutex);
    const SDL_Surface* picture = icons ? icons->ownPicture(chosenProfile, name) : nullptr;
    return picture != nullptr ? std::optional<Canvas>(fromSurface(*picture)) : std::nullopt;
}

// The picture of a profile's whole controller.
std::optional<Canvas> controllerPicture(const std::string& profile) {
    const std::lock_guard lock(mutex);
    const SDL_Surface* picture = icons ? icons->picture(profile, "controller") : nullptr;
    return picture != nullptr ? std::optional<Canvas>(fromSurface(*picture)) : std::nullopt;
}

std::string chosenProfileName() {
    const std::lock_guard lock(mutex);
    return chosenProfile;
}

constexpr float kSheetSize = 256; // Of all the sheets with buttons, in the game's pixels.

// Where a button is drawn on a sheet, such as the game's or one of the player's
// own: the part of its place that is not see-through. The shadows around the
// game's own buttons are.
Area measureDrawn(const game_window::TextureImage& sheet, const Item& item) {
    constexpr std::uint32_t kLeastAlpha = 128;

    if (sheet.pixels.size() < std::size_t{sheet.width} * sheet.height) {
        return {}; // Kept compressed.
    }

    const float scaleX = static_cast<float>(sheet.width) / kSheetSize;
    const float scaleY = static_cast<float>(sheet.height) / kSheetSize;
    const auto right = static_cast<std::uint32_t>((item.x + item.width) * scaleX);
    const auto bottom = static_cast<std::uint32_t>((item.y + item.height) * scaleY);
    Area drawn;

    for (auto y = static_cast<std::uint32_t>(item.y * scaleY); y < bottom; ++y) {
        for (auto x = static_cast<std::uint32_t>(item.x * scaleX); x < right; ++x) {
            if (sheet.pixels[std::size_t{y} * sheet.width + x] >> 24 >= kLeastAlpha) {
                drawn.add(static_cast<float>(x), static_cast<float>(y));
                drawn.add(static_cast<float>(x + 1), static_cast<float>(y + 1));
            }
        }
    }

    return {drawn.left / scaleX, drawn.top / scaleY, drawn.right / scaleX, drawn.bottom / scaleY};
}

// The same, measured once for each button of a sheet. Empty until the sheet is
// decoded.
Area whereDrawn(std::shared_ptr<const game_window::TextureImage> sheet, const Item& item) {
    struct Measured {
        std::weak_ptr<const game_window::TextureImage> sheet;
        Area area;
    };

    if (!sheet->isDecoded() && sheet->meanwhile) {
        sheet = sheet->meanwhile;
    }

    if (!sheet->isDecoded()) {
        return {};
    }

    static std::map<const Item*, Measured> measured;
    Measured& known = measured[&item];
    if (known.sheet.lock() != sheet) {
        known = {sheet, measureDrawn(*sheet, item)};
    }

    return known.area;
}

// Where the controller was last drawn on the screen. Used by the game's drawing
// thread only.
Area controllerOnScreen;

} // namespace

void setFolders(const std::filesystem::path& iconFolder, const std::filesystem::path& gameData) {
    const std::lock_guard lock(mutex);
    icons = std::make_unique<retricky::input::ButtonIcons>(gameData, iconFolder);
}

void setProfile(const std::string& profile) {
    const std::lock_guard lock(mutex);
    chosenProfile = profile;
    const auto has = [&](const std::string& name) {
        return icons && icons->ownPicture(profile, name) != nullptr;
    };

    chosenHasPictures =
        has("controller") || std::any_of(kRaceItems.begin(), kRaceItems.end(),
                                         [&](const Item& item) { return has(item.icon); });
    if (has("controller")) {
        chosenController = controllerOf(retricky::settings::consoleOf(profile));
    } else {
        const bool isInGame = icons && icons->picture(profile, "controller") != nullptr;
        chosenController = isInGame ? &kXboxController : nullptr;
    }

    pictureSizes.clear();
    for (const Item& item : kRaceItems) {
        if (const SDL_Surface* picture = icons ? icons->ownPicture(profile, item.icon) : nullptr) {
            pictureSizes[item.icon] = {static_cast<float>(picture->w),
                                       static_cast<float>(picture->h)};
        }
    }

    ++choices;
}

std::uint32_t choice() {
    return choices;
}

bool hasPictures() {
    return chosenHasPictures;
}

bool isRedrawn(Sheet sheet) {
    // The Xbox's screens with lines to its buttons change too.
    const bool hasLines =
        sheet == Sheet::kMenus || sheet == Sheet::kLoading || sheet == Sheet::kBasicControls;
    return chosenHasPictures || (hasLines && chosenController == &kXboxController);
}

std::optional<Sheet> sheetWithHash(std::uint64_t contentHash) {
    switch (contentHash) {
    case 0x7D16F4697D06F9A4ull:
        return Sheet::kRace;
    case 0x192ED96C355BEB6Dull:
        return Sheet::kLesson;
    case 0x20F3FCAA821CD2A4ull:
        return Sheet::kTips;
    case 0x0D4CDAE8EF7BEF83ull:
        return Sheet::kMenus;
    case 0x709A3FFCB0872A0Cull:
        return Sheet::kLoading;
    case 0xA25DB8754589E372ull:
        return Sheet::kBasicControls;
    default:
        return std::nullopt;
    }
}

void redraw(Sheet sheet, game_window::TextureImage& image, std::uint32_t times) {
    const int width = static_cast<int>(image.width);
    const int height = static_cast<int>(image.height);
    const int scale = static_cast<int>(times);
    const Canvas original = fromPixels(image.pixels, width / scale, height / scale);
    const auto fullSize = [&](const Canvas& picture) {
        Canvas result = resized(picture, width, height);
        result.scale = static_cast<float>(scale);
        return result;
    };
    Canvas canvas = fullSize(original);

    const Controller* controller = chosenController;
    const std::string profile = chosenProfileName();
    if (sheet == Sheet::kBasicControls) {
        if (const std::optional<Canvas> screen = ownPicture("basic_controls")) {
            canvas = fullSize(*screen);
        } else if (controller == &kXboxController) {
            if (const std::optional<Canvas> picture = controllerPicture(profile)) {
                changeBasicControls(canvas, *picture);
            }
        } else if (controller != nullptr) {
            const std::optional<Canvas> picture = controllerPicture(profile);
            if (const std::optional<Canvas> xbox = controllerPicture("xbox"); picture && xbox) {
                Canvas background = original;
                eraseController(background, *xbox);
                canvas = fullSize(background);
                drawBasicControls(canvas, *controller, *picture);
            }
        }
    } else {
        for (const Item& item : itemsOn(sheet)) {
            if (const std::optional<Canvas> picture = ownPicture(item.icon)) {
                replaceItem(canvas, item, *picture);
            }
        }
    }

    const Stage* stage = stageOf(sheet);
    const bool isNew = controller != &kXboxController; // Without lines, the Xbox's is as it was.
    if (stage != nullptr && controller != nullptr && (isNew || stage->texts != nullptr)) {
        if (const std::optional<Canvas> picture = controllerPicture(profile)) {
            replaceController(canvas, *stage, *controller, *picture);
        }
    }

    image.pixels = toPixels(canvas);
    image.smallerLevels.clear();
    for (std::uint32_t level = 1; level < image.levels; ++level) {
        canvas = resized(canvas, canvas.width / 2, canvas.height / 2);
        image.smallerLevels.push_back(toPixels(canvas));
    }
}

namespace {

struct FaceIcon {
    std::string_view icon;
    retricky::settings::Control control;
};
constexpr std::array kFaceIcons = {
    FaceIcon{"a", retricky::settings::Control::kA},
    FaceIcon{"b", retricky::settings::Control::kB},
    FaceIcon{"x", retricky::settings::Control::kX},
    FaceIcon{"y", retricky::settings::Control::kY},
};

} // namespace

std::optional<Button> buttonAt(Sheet sheet, const Area& onSheet,
                               const std::shared_ptr<const game_window::TextureImage>& shown,
                               bool isOwnSheet) {
    const Point middle = {onSheet.middle().x * kSheetSize, onSheet.middle().y * kSheetSize};
    const std::span<const Item> items = itemsOn(sheet);
    const auto item = std::ranges::find_if(items, [&](const Item& candidate) {
        return middle.x > candidate.x && middle.x < candidate.x + candidate.width &&
               middle.y > candidate.y && middle.y < candidate.y + candidate.height &&
               onSheet.width() * kSheetSize <= candidate.width + 2 * kEdge;
    });

    if (item == items.end()) {
        return std::nullopt;
    }

    const std::string_view icon = item->icon;
    Button button;
    if (const auto face = std::ranges::find(kFaceIcons, icon, &FaceIcon::icon);
        face != kFaceIcons.end()) {
        button.kind = Button::Kind::kFace;
        button.face = face->control;
    } else if (icon == "white" || icon == "black" || icon == "left_trigger" ||
               icon == "right_trigger") {
        button.kind = Button::Kind::kShoulder;
    }

    const Area room = roomFor(*item);
    Size seen = {room.width(), room.height()};
    const auto onWholeSheet = [](const Area& area) {
        return Area{area.left / kSheetSize, area.top / kSheetSize, area.right / kSheetSize,
                    area.bottom / kSheetSize};
    };

    {
        const std::lock_guard lock(mutex);
        const auto picture = pictureSizes.find(icon);
        if (!isOwnSheet && picture != pictureSizes.end()) {
            const Size size = picture->second;
            const float scale = std::min(seen.width / size.width, seen.height / size.height);
            seen = {size.width * scale, size.height * scale};
            button.redrawn = true;
        }
    }

    if (!button.redrawn) {
        const Area drawn = shown ? whereDrawn(shown, *item) : Area{};
        const bool isDrawn = drawn.width() > 0;
        button.redrawn = isOwnSheet && isDrawn;
        button.seen = isDrawn ? onWholeSheet(drawn) : onSheet;
        return button;
    }

    const Point center = room.middle();
    button.seen = onWholeSheet({center.x - seen.width / 2, center.y - seen.height / 2,
                                center.x + seen.width / 2, center.y + seen.height / 2});
    return button;
}

Point fromTo(Sheet sheet, retricky::settings::Control from, retricky::settings::Control to) {
    const std::span<const Item> items = itemsOn(sheet);
    const auto placeOf = [&](retricky::settings::Control control) {
        const auto face = std::ranges::find(kFaceIcons, control, &FaceIcon::control);
        return std::ranges::find_if(items, [&](const Item& item) {
            return face != kFaceIcons.end() && item.icon == face->icon;
        });
    };
    const auto start = placeOf(from);
    const auto end = placeOf(to);
    if (start == items.end() || end == items.end()) {
        return {};
    }
    return {(end->x - start->x) / kSheetSize, (end->y - start->y) / kSheetSize};
}

bool hasMarks(Sheet sheet) {
    return sheet == Sheet::kLesson || sheet == Sheet::kTips;
}

Point markMove(const Area& onSheet, const Area& onScreen) {
    const Controller* controller = chosenController;
    if (controller == nullptr || controller == &kXboxController) {
        return {};
    }

    // The controller is the large picture in the sheet's corner; the marks are
    // small, and to its right.
    if (onSheet.left < 0.01f && onSheet.width() > 0.5f) {
        controllerOnScreen = onScreen;
        return {};
    }

    if (onSheet.left * kSheetSize < kLessonStage.sheetArea.right - 5 ||
        controllerOnScreen.width() <= 0) {
        return {};
    }

    // The button it is on, or at least near.
    const float scale = controllerOnScreen.width() / (kLessonStage.sheetArea.right - 1);
    const Point middle = {(onScreen.middle().x - controllerOnScreen.left) / scale,
                          (onScreen.middle().y - controllerOnScreen.top) / scale};
    constexpr float kNear = 12;

    float nearest = kNear;
    int found = kParts;
    for (int part = 0; part < kParts; ++part) {
        const Spot& spot = kXboxSpots[static_cast<std::size_t>(part)];

        const float distance = std::hypot(spot.x - middle.x, spot.y - middle.y);
        if (distance < nearest) {
            nearest = distance;
            found = part;
        }
    }

    if (found == kParts) {
        return {};
    }

    const Spot from = kXboxSpots[static_cast<std::size_t>(found)];
    Spot to = spotIn(placeOf(*controller, kLessonStage), *controller, static_cast<Part>(found));
    if (found == kLeftTrigger || found == kRightTrigger) {
        to.x += found == kLeftTrigger ? -kArrowTip.x : kArrowTip.x;
        to.y -= kArrowTip.y;
    }

    return {(to.x - from.x) * scale, (to.y - from.y) * scale};
}

} // namespace controller_pictures
