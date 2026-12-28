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
constexpr float kDesignShape = 32.0f / 9.0f;

// How far up from its middle a screen shows, without the extra for the lean.
constexpr float kShownAboveMiddle = 245.0f;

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

Point operator-(Point a, Point b) {
    return {a.x - b.x, a.y - b.y};
}
float dot(Point a, Point b) {
    return a.x * b.x + a.y * b.y;
}
float length(Point a) {
    return std::sqrt(dot(a, a));
}
// How the artwork is laid out for the player's screen. A wider field of view
// makes the doors smaller, so more has to be painted around them. The black at
// the bottom, which gets lower towards the sides, then grows with that space.
struct Layout {
    float reach = kDesignReach; // How far out beside the doors it is painted.
    float top = kScreenMiddle - kAboveMiddle;
    float bottom = kScreenMiddle + kBelowMiddle;
    float pixelsPerUnit = kPixelsPerUnit;
    float larger = 1; // The size of the black at the bottom, against the design.

    // From the middle of the screen to its sides, and to its top and bottom.
    float screenAcross = kShownAboveMiddle * kDesignShape;
    float screenDown = kShownAboveMiddle;

    static Layout forScreen(float widthOverHeight, float fieldOfView) {
        // The title screen's own field of view, from top to bottom.
        constexpr float kTitleView = 0.859f;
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

        layout.screenDown = kShownAboveMiddle * more;
        layout.screenAcross = layout.screenDown * widthOverHeight;
        return layout;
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

// The plain colour the sides turn into: an orange as in the title picture.
constexpr Colour kPlainColour = {0.89f, 0.56f, 0.14f};

constexpr Colour kLogoEdgeBlue = {0.39f, 0.71f, 0.90f};

// ---- The title picture ----

using Images = std::array<std::shared_ptr<const game_window::TextureImage>, kPanels>;

// The colour of the title picture near its sides, for the artwork to carry on
// from.
struct SideColours {
    Colour left;
    Colour right;
};

SideColours measureSides(const Images& panels) {
    // The average of some columns and all rows between the picture's black
    // bands. The columns are past its dark border, and beside the logo and the
    // riders.
    const auto average = [&panels](int firstColumn, int lastColumn) {
        constexpr int kFirstRow = 62;
        constexpr int kLastRow = 424;
        Colour sum;
        float count = 0;

        for (int y = kFirstRow; y <= kLastRow; ++y) {
            for (int x = firstColumn; x <= lastColumn; ++x) {
                const int panel = (x / kPanelSize) * 2 + y / kPanelSize;
                const int place = (y % kPanelSize) * kPanelSize + x % kPanelSize;
                const std::uint32_t rgba = panels[static_cast<std::size_t>(panel)]
                                               ->pixels[static_cast<std::size_t>(place)];
                sum.r += static_cast<float>(rgba & 0xFF);
                sum.g += static_cast<float>((rgba >> 8) & 0xFF);
                sum.b += static_cast<float>((rgba >> 16) & 0xFF);
                ++count;
            }
        }

        const float share = 1 / (255.0f * count);
        return Colour{sum.r * share, sum.g * share, sum.b * share};
    };

    // The left is a dull brown, which would stand out as a dark band between
    // the logo and the plain colour: a little brighter.
    constexpr float kBrighter = 0.35f;
    return {mix(average(50, 100), kPlainColour, kBrighter), average(440, 470)};
}

// ---- The artwork ----

struct Painted {
    Colour colour;
    float cover = 1; // 0 leaves the title picture as it is.
};

class Painter {
  public:
    Painter(const Images& panels, const Layout& layout)
        : sides_(measureSides(panels)), layout_(layout) {}

    // The artwork at a point in the doors' coordinates, vignette included.
    Painted at(Point p) const {
        const Painted plain = withoutVignette(p);
        const float light = vignette(p);

        // Darkens the artwork, and the title picture where that shows through.
        const float cover = 1 - (1 - plain.cover) * light;
        if (cover <= 0) {
            return plain;
        }
        const float share = plain.cover * light / cover;
        const Colour colour = plain.colour;
        return {{colour.r * share, colour.g * share, colour.b * share}, cover};
    }

  private:
    // How far around the picture its colours reach, and how far inside the
    // doors' sides they start to turn into the plain one.
    static constexpr float kBlendDistance = 380.0f;
    static constexpr float kBlendInside = 60.0f;

    Painted withoutVignette(Point p) const {
        const bool left = p.x < kMiddle;
        // How far out from the doors' side: negative on the doors.
        const float out = left ? -p.x : p.x - kDoorsWidth;
        const float covered = cover(p, out);
        // Nothing to work out where the title picture shows, or in the black
        // below it.
        if (covered <= 0 || (out < -20.0f && p.y > kPictureBottom)) {
            return {{0, 0, 0}, covered};
        }

        // The picture's own colours around it, which turn into the plain one
        // further out.
        const Colour near = mix(sides_.left, sides_.right, step(0.0f, kDoorsWidth, p.x));
        const Point away = {std::max(out + kBlendInside, 0.0f), std::max(kPictureTop - p.y, 0.0f)};
        Colour colour = mix(near, kPlainColour, step(0.0f, kBlendDistance, length(away)));
        if (p.y < kPictureTop + 1.0f) {
            paintLogoTip(p, colour);
        }
        return {fadedAtBottom(p, out, colour), covered};
    }

    // How much light the vignette leaves: all in the middle of the screen, less
    // towards its edges and the least in its corners.
    float vignette(Point p) const {
        constexpr float kStart = 0.55f; // 1 is the middle of a screen's edge.
        constexpr float kEnd = 1.45f;   // Just past the corners.
        constexpr float kDarkest = 0.85f;
        const Point fromMiddle = {(p.x - kMiddle) / layout_.screenAcross,
                                  (p.y - kScreenMiddle) / layout_.screenDown};
        return 1 - kDarkest * step(kStart, kEnd, length(fromMiddle));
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
        const float end = kPictureBottom + 330.0f * larger * side;
        const float start =
            std::max(end - 10.0f - 200.0f * larger * std::sqrt(side), kPictureBottom);
        const float light = step(std::max(end, start + 1.0f), start, p.y);
        return {colour.r * light, colour.g * light, colour.b * light};
    }

    // How much the artwork covers: nothing on the title picture itself, all
    // beside it, and a soft change between.
    static float cover(Point p, float out) {
        // It starts beside the logo on the left and the riders on the right.
        const float beside = step(p.x < kMiddle ? -165.0f : -120.0f, -40.0f, out);

        // The logo reaches the top edge: a thin change there.
        constexpr float kTipAcross = 280.0f * kDoorsWidth / kPictureSize;
        const float soft = 1.5f + 50.0f * step(24.0f, 130.0f, std::abs(p.x - kTipAcross));
        const float above = step(kPictureTop + soft, kPictureTop, p.y);
        const float below = step(kPictureBottom - 0.5f, kPictureBottom + 0.5f, p.y);
        return std::max({beside, above, below});
    }

    SideColours sides_;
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
