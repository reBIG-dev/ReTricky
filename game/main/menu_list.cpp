// See menu_list.h.

#include "menu_list.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <utility>

namespace menu_list {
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

// The notes, between the band's left side and the slider. Shown larger like a TV, the
// menus lose about 25 pixels at each side.
constexpr float kNotesLeft = 38.0f;
constexpr float kNotesRight = kArrowLeft - 14.0f;
constexpr float kNotesMargin = 10.0f;      // To the band's bottom.
constexpr float kNoteLineHeight = 37.0f;   // For letters of the font's own size.
constexpr float kNoteSize = 0.7f;          // Of the titles' letters.
constexpr float kSmallestNoteSize = 0.45f; // The same.
constexpr float kTitleHeight = 36.0f;

constexpr float kShadowMove = 2.0f; // Of the titles, to the right and down.

constexpr std::uint32_t kShadow = 0xFF000000;
constexpr std::uint32_t kBandColour = 0xA6000000; // Black, 65%.
constexpr std::uint32_t kWhite = 0xFFFFFFFF;
constexpr std::uint32_t kLightGrey = 0xFFD9D9D9;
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
// first title and at the bottom for the last. They are always there, as a frame.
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

// The place of the space nearest to the middle, or npos.
std::size_t middleSpace(std::string_view text) {
    const auto fromMiddle = [&text](std::size_t place) {
        return std::abs(static_cast<int>(place) - static_cast<int>(text.size() / 2));
    };
    std::size_t nearest = text.find(' ');
    for (std::size_t place = nearest; place != std::string_view::npos;
         place = text.find(' ', place + 1)) {
        if (fromMiddle(place) < fromMiddle(nearest)) {
            nearest = place;
        }
    }
    return nearest;
}

std::string cutToFit(const game_pictures::Font& font, std::string text, float width) {
    constexpr std::string_view kCut = "...";
    if (widthOf(font, text) <= width) {
        return text;
    }
    while (!text.empty() && (text.back() == ' ' || widthOf(font, text + "...") > width)) {
        text.pop_back();
    }
    return text.append(kCut);
}

// As many words on each line as fit. The last line there can be is cut short.
std::vector<std::string> wrapped(const game_pictures::Font& font, std::string_view text,
                                 float width) {
    constexpr std::size_t kMostLines = 3;
    std::vector<std::string> lines;
    while (!text.empty() && lines.size() + 1 < kMostLines) {
        std::size_t end = 0; // Of the words that fit.
        for (std::size_t next = 0; next != std::string_view::npos && end == next;) {
            next = text.find(' ', end == 0 ? 0 : end + 1);
            const std::string_view words = text.substr(0, next);
            if (widthOf(font, words) <= width || end == 0) {
                end = words.size();
            }
        }
        lines.push_back(cutToFit(font, std::string(text.substr(0, end)), width));
        text.remove_prefix(std::min(end + 1, text.size()));
    }
    if (!text.empty()) {
        lines.push_back(cutToFit(font, std::string(text), width));
    }
    return lines;
}

} // namespace

int firstShown(int before, int marked, int count, int rows) {
    const int withMarked = std::clamp(before, marked - rows + 1, marked);
    return std::clamp(withMarked, 0, std::max(count - rows, 0));
}

float widthOf(const game_pictures::Font& font, std::string_view text) {
    float width = 0;
    for (const char character : text) {
        const auto letter = std::ranges::find(font.letters, static_cast<unsigned char>(character),
                                              &game_pictures::Letter::character);
        width += letter != font.letters.end() ? static_cast<float>(letter->advance) : 0.0f;
    }
    return width;
}

std::vector<NoteLine> layOutNotes(const game_pictures::Font& font,
                                  const std::vector<std::string>& notes, float letterSize) {
    constexpr float kRoom = kNotesRight - kNotesLeft;
    const float largest = kNoteSize * letterSize;
    const float smallest = kSmallestNoteSize * letterSize;

    std::vector<NoteLine> lines;
    for (const std::string& note : notes) {
        if (note.empty()) {
            continue;
        }

        const float width = widthOf(font, note);
        const std::size_t space = middleSpace(note);
        if (width * smallest <= kRoom || space == std::string::npos) {
            const float size = std::clamp(kRoom / std::max(width, 1.0f), smallest, largest);
            lines.push_back({cutToFit(font, note, kRoom / size), size, 0});
            continue;
        }

        const auto fits = [&font, smallest](const std::string& line) {
            return widthOf(font, line) * smallest <= kRoom;
        };
        const std::string halves[] = {note.substr(0, space), note.substr(space + 1)};
        if (!fits(halves[0]) || !fits(halves[1])) {
            for (std::string& line : wrapped(font, note, kRoom / smallest)) {
                lines.push_back({std::move(line), smallest, 0});
            }
            continue;
        }

        const float wider = std::max(widthOf(font, halves[0]), widthOf(font, halves[1]));
        const float size = std::clamp(kRoom / std::max(wider, 1.0f), smallest, largest);
        for (const std::string& half : halves) {
            lines.push_back({half, size, 0});
        }
    }

    float top = kBandBottom - kNotesMargin;
    for (auto line = lines.rbegin(); line != lines.rend(); ++line) {
        top -= kNoteLineHeight * line->letterSize;
        line->top = top;
    }
    return lines;
}

int rowsAbove(const std::vector<NoteLine>& notes, int most) {
    if (notes.empty()) {
        return most;
    }
    const float room = notes.front().top - kFirstLine - kTitleHeight;
    return std::clamp(static_cast<int>(room / kLineHeight) + 1, 1, most);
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

int draw(const View& view, const game_pictures::Font& font, const Pictures& pictures) {
    const Drawing drawing(view.zoom);
    std::vector<Vertex> band;
    addArea(band, {kMiddleX - kBandReach, kBandTop, kMiddleX + kBandReach, kBandBottom}, {},
            kBandColour);
    drawing.add(nullptr, std::move(band));

    std::vector<Vertex> lines;
    const auto addText = [&](std::string_view text, const Line& line) {
        Line shadow = line;
        shadow.middle += kShadowMove;
        shadow.top += kShadowMove;
        shadow.colour = kShadow;
        for (const Line& drawn : {shadow, line}) {
            const std::vector<Vertex> letters = layOut(font, text, drawn);
            lines.insert(lines.end(), letters.begin(), letters.end());
        }
    };

    const std::vector<NoteLine> notes = layOutNotes(font, view.notes, view.letterSize);
    const int rows = rowsAbove(notes, view.mostRows);
    const int count = static_cast<int>(view.titles.size());
    const int first = firstShown(view.first, view.marked, count, rows);
    for (int row = 0; row < rows && first + row < count; ++row) {
        const int title = first + row;
        Line line;
        line.middle = view.middle;
        line.top = kFirstLine + kLineHeight * static_cast<float>(row);
        line.letterSize = view.letterSize;
        line.colour = title == view.marked ? kGold : kWhite;
        addText(view.titles[static_cast<std::size_t>(title)], line);
    }

    for (const NoteLine& note : notes) {
        Line line;
        line.middle = (kNotesLeft + kNotesRight) / 2;
        line.top = note.top;
        line.letterSize = note.letterSize;
        line.colour = kLightGrey;
        addText(note.text, line);
    }
    if (!lines.empty()) {
        drawing.add(pictures.letters, std::move(lines));
    }

    drawSlider(drawing, view, pictures);
    return first;
}

} // namespace menu_list
