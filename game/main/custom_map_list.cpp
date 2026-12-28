// See custom_map_list.h.

#include "custom_map_list.h"

#include <algorithm>
#include <utility>

namespace custom_map_list {
namespace {

using game_window::Vertex;
using Picture = std::shared_ptr<const game_window::TextureImage>;

// In the game's pixels, 640 x 480.
constexpr float kMiddleX = 320.0f;
constexpr float kMiddleY = 240.0f;
constexpr float kBandTop = 84.0f;
constexpr float kBandBottom = 384.0f;
constexpr float kBandReach = 2000.0f; // To each side: past the edge of any screen.
constexpr float kFirstLine = 112.0f;
constexpr float kLineHeight = 40.0f;
constexpr float kArrowLeft = 568.0f;
constexpr float kArrowSize = 24.0f;
constexpr float kArrowMargin = 12.0f; // To the band's edge.
constexpr float kTrackMargin = 6.0f;  // Between an arrow and the track.
constexpr float kTrackWidth = 6.0f;
constexpr float kSliderHeight = 22.0f;

constexpr float kShadowMove = 2.0f; // Of the titles, to the right and down.

constexpr std::uint32_t kShadow = 0xFF000000;
constexpr std::uint32_t kBandColour = 0xA6000000; // Black, 65%.
constexpr std::uint32_t kWhite = 0xFFFFFFFF;
constexpr std::uint32_t kGold = 0xFFF3BA1B; // That of what is marked in the menus.

struct Area {
    float left = 0;
    float top = 0;
    float right = 0;
    float bottom = 0;
};

Vertex vertexAt(float x, float y, float u, float v, std::uint32_t colour) {
    Vertex vertex;
    vertex.x = x;
    vertex.y = y;
    vertex.colour = colour;
    vertex.texture[0] = {u, v, 0, 1};
    return vertex;
}

void addArea(std::vector<Vertex>& triangles, const Area& onScreen, const Area& onPicture,
             std::uint32_t colour) {
    const Vertex topLeft =
        vertexAt(onScreen.left, onScreen.top, onPicture.left, onPicture.top, colour);
    const Vertex topRight =
        vertexAt(onScreen.right, onScreen.top, onPicture.right, onPicture.top, colour);
    const Vertex bottomRight =
        vertexAt(onScreen.right, onScreen.bottom, onPicture.right, onPicture.bottom, colour);
    const Vertex bottomLeft =
        vertexAt(onScreen.left, onScreen.bottom, onPicture.left, onPicture.bottom, colour);
    triangles.insert(triangles.end(),
                     {topLeft, topRight, bottomRight, topLeft, bottomRight, bottomLeft});
}

class Drawing {
  public:
    explicit Drawing(float zoom) : zoom_(zoom) {}

    void add(const Picture& picture, std::vector<Vertex> triangles) const {
        for (Vertex& vertex : triangles) {
            vertex.x = kMiddleX + (vertex.x - kMiddleX) * zoom_;
            vertex.y = kMiddleY + (vertex.y - kMiddleY) * zoom_;
        }

        game_window::DrawSettings settings;
        settings.textures[0] = picture;
        settings.sampling[0].addressU = game_window::TextureSampling::kClamp;
        settings.sampling[0].addressV = game_window::TextureSampling::kClamp;
        settings.sampling[0].mipFilter = game_window::TextureSampling::kLinear;
        settings.states.blend = true;
        settings.states.blendSource = 0x302;      // Source alpha.
        settings.states.blendDestination = 0x303; // One minus source alpha.
        settings.states.depthWrite = false;
        game_window::drawTriangles(settings, std::move(triangles));
    }

    // upsideDown: from its bottom to its top.
    void addPicture(const Picture& picture, const Area& area, bool upsideDown = false) const {
        if (!picture) {
            return;
        }
        const Area whole = upsideDown ? Area{0, 1, 1, 0} : Area{0, 0, 1, 1};
        std::vector<Vertex> triangles;
        addArea(triangles, area, whole, kWhite);
        add(picture, std::move(triangles));
    }

  private:
    float zoom_;
};

// The arrows, the track between them and the slider on it, which is at the top for the
// first map and at the bottom for the last. They are always there, as a frame.
void drawSlider(const Drawing& drawing, const View& view, const Pictures& pictures) {
    const float arrowRight = kArrowLeft + kArrowSize;
    const float upperArrow = kBandTop + kArrowMargin;
    const float lowerArrow = kBandBottom - kArrowMargin - kArrowSize;
    drawing.addPicture(pictures.arrow,
                       {kArrowLeft, upperArrow, arrowRight, upperArrow + kArrowSize});
    drawing.addPicture(pictures.arrow,
                       {kArrowLeft, lowerArrow, arrowRight, lowerArrow + kArrowSize}, true);

    const float left = kArrowLeft + (kArrowSize - kTrackWidth) / 2;
    const float right = left + kTrackWidth;
    const float top = upperArrow + kArrowSize + kTrackMargin;
    const float bottom = lowerArrow - kTrackMargin;
    drawing.addPicture(pictures.track, {left, top, right, bottom});

    const auto count = static_cast<float>(view.titles.size());
    const float place = count > 1 ? static_cast<float>(view.marked) / (count - 1) : 0.0f;
    const float sliderTop = top + (bottom - top - kSliderHeight) * place;
    drawing.addPicture(pictures.slider, {left, sliderTop, right, sliderTop + kSliderHeight});
}

} // namespace

int firstShown(int before, int marked, int count) {
    const int withMarked = std::clamp(before, marked - kRows + 1, marked);
    return std::clamp(withMarked, 0, std::max(count - kRows, 0));
}

std::vector<Vertex> layOut(const game_pictures::Font& font, std::string_view text,
                           const Line& line) {
    std::vector<const game_pictures::Letter*> letters;
    float width = 0;
    for (const char character : text) {
        const auto letter = std::ranges::find(font.letters, static_cast<unsigned char>(character),
                                              &game_pictures::Letter::character);
        if (letter != font.letters.end()) {
            letters.push_back(&*letter);
            width += static_cast<float>(letter->advance) * line.letterSize;
        }
    }

    std::vector<Vertex> triangles;
    float pen = line.middle - width / 2;
    for (const game_pictures::Letter* letter : letters) {
        const float left = pen + static_cast<float>(letter->left) * line.letterSize;
        const float top = line.top + static_cast<float>(letter->top) * line.letterSize;
        const Area onScreen = {left, top,
                               left + static_cast<float>(letter->width) * line.letterSize,
                               top + static_cast<float>(letter->height) * line.letterSize};
        const Area onPicture = {static_cast<float>(letter->x) / font.pictureSize,
                                static_cast<float>(letter->y) / font.pictureSize,
                                static_cast<float>(letter->x + letter->width) / font.pictureSize,
                                static_cast<float>(letter->y + letter->height) / font.pictureSize};
        addArea(triangles, onScreen, onPicture, line.colour);
        pen += static_cast<float>(letter->advance) * line.letterSize;
    }
    return triangles;
}

void draw(const View& view, const game_pictures::Font& font, const Pictures& pictures) {
    const Drawing drawing(view.zoom);
    std::vector<Vertex> band;
    addArea(band, {kMiddleX - kBandReach, kBandTop, kMiddleX + kBandReach, kBandBottom}, {},
            kBandColour);
    drawing.add(nullptr, std::move(band));

    std::vector<Vertex> lines;
    const int count = static_cast<int>(view.titles.size());
    for (int row = 0; row < kRows && view.first + row < count; ++row) {
        const int map = view.first + row;
        Line line;
        line.top = kFirstLine + kLineHeight * static_cast<float>(row);
        line.letterSize = view.letterSize;
        line.colour = map == view.marked ? kGold : kWhite;

        const std::string& title = view.titles[static_cast<std::size_t>(map)];
        Line shadow = line;
        shadow.middle += kShadowMove;
        shadow.top += kShadowMove;
        shadow.colour = kShadow;
        for (const Line& drawn : {shadow, line}) {
            const std::vector<Vertex> letters = layOut(font, title, drawn);
            lines.insert(lines.end(), letters.begin(), letters.end());
        }
    }
    if (!lines.empty()) {
        drawing.add(pictures.letters, std::move(lines));
    }

    drawSlider(drawing, view, pictures);
}

} // namespace custom_map_list
