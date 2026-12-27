// See cheat_title.h.

#include "cheat_title.h"

#include "game_cheats.h"
#include "own_pictures.h"
#include "rider_stats.h"

#include "retricky/core/log.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

namespace cheat_title {
namespace {

constexpr std::string_view kText = "BROKEN STATS ENABLED";

// In the game's pixels, 640 x 480. The box with a trick's score starts at about
// 55, which leaves room for two small lines of text between them.
constexpr float kTop = 16.0f;
constexpr float kBottom = 34.0f;
constexpr float kMiddle = 320.0f;
constexpr float kLetterSize = 0.75f; // Of the size they have in the font.
constexpr float kShadowMove = 1.5f;  // To the right and down.

constexpr std::uint32_t kRed = 0xFFF01818;
constexpr std::uint32_t kShadow = 0xB0000000;

std::filesystem::path gameDataFolder;

// Used by the game's thread only.
struct Letters {
    game_pictures::Font font;
    std::uint64_t contentHash = 0;
    std::shared_ptr<const game_window::TextureImage> picture;
};

std::optional<Letters> readLetters() {
    game_pictures::Reader reader(gameDataFolder);
    const game_pictures::Source source = game_pictures::largeLetters();
    std::optional<game_pictures::Picture> picture = reader.read(source);
    std::optional<game_pictures::Font> font = reader.readFont(source);
    if (!picture || !font) {
        retricky::core::logWarning("cheat-title",
                                   "The game's large letters cannot be read, so the title "
                                   "for broken stats is not shown");
        return std::nullopt;
    }
    return Letters{std::move(*font), picture->contentHash,
                   std::make_shared<const game_window::TextureImage>(std::move(picture->image))};
}

bool shown = false; // In the frame drawn last.

} // namespace

void setGameData(const std::filesystem::path& gameData) {
    gameDataFolder = gameData;
}

float bottom() {
    return shown ? kBottom * game_window::hudSize() : 0.0f;
}

std::vector<game_window::Vertex> layOut(const game_pictures::Font& font, std::string_view text,
                                        float size) {
    const float scale = kLetterSize * size;
    std::vector<const game_pictures::Letter*> letters;
    float width = 0;
    for (const char character : text) {
        const auto letter = std::ranges::find(font.letters, static_cast<unsigned char>(character),
                                              &game_pictures::Letter::character);
        if (letter != font.letters.end()) {
            letters.push_back(&*letter);
            width += static_cast<float>(letter->advance) * scale;
        }
    }

    std::vector<game_window::Vertex> triangles;
    const auto addLine = [&](float move, std::uint32_t colour) {
        float pen = kMiddle - width / 2 + move * size;
        const float top = (kTop + move) * size;
        for (const game_pictures::Letter* letter : letters) {
            // right and down: 0 or 1, the letter's corner.
            const auto corner = [&](int right, int down) {
                const int across = right * letter->width;
                const int along = down * letter->height;
                game_window::Vertex vertex;
                vertex.x = pen + static_cast<float>(letter->left + across) * scale;
                vertex.y = top + static_cast<float>(letter->top + along) * scale;
                vertex.colour = colour;
                vertex.texture[0] = {static_cast<float>(letter->x + across) / font.pictureSize,
                                     static_cast<float>(letter->y + along) / font.pictureSize, 0,
                                     1};
                return vertex;
            };

            triangles.insert(triangles.end(), {corner(0, 0), corner(1, 0), corner(1, 1),
                                               corner(0, 0), corner(1, 1), corner(0, 1)});
            pen += static_cast<float>(letter->advance) * scale;
        }
    };

    addLine(kShadowMove, kShadow);
    addLine(0, kRed);
    return triangles;
}

void draw(bool isLoading) {
    shown = false;
    if (isLoading || !game_cheats::courseLoaded() || !rider_stats::raceHasBrokenStats()) {
        return;
    }
    static const std::optional<Letters> letters = readLetters();
    if (!letters) {
        return;
    }
    shown = true;

    game_window::DrawSettings settings;
    settings.textures[0] = letters->picture;
    settings.sampling[0].addressU = game_window::TextureSampling::kClamp;
    settings.sampling[0].addressV = game_window::TextureSampling::kClamp;
    // The player's own letters, if there are any (see own_pictures.h).
    if (game_window::hdHud()) {
        if (auto own = own_pictures::replacementFor(letters->contentHash)) {
            settings.textures[0] = std::move(own);
            settings.sampling[0].mipFilter = game_window::TextureSampling::kLinear;
        }
    }
    settings.states.blend = true;
    settings.states.blendSource = 0x302;      // Source alpha.
    settings.states.blendDestination = 0x303; // One minus source alpha.
    settings.states.depthWrite = false;
    game_window::drawTriangles(settings, layOut(letters->font, kText, game_window::hudSize()));
}

} // namespace cheat_title
