#include "launcher_art.h"

#include "retricky/core/settings_file.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <numbers>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace retricky::launcher {

namespace {

// If mainColour is given, it becomes the picture's.
SDL_Texture* loadPicture(SDL_Renderer* renderer, const std::filesystem::path& path,
                         MainColour* mainColour = nullptr) {
    if (path.empty() || !std::filesystem::exists(path)) {
        return nullptr;
    }

    SDL_Surface* surface = SDL_LoadSurface(path.string().c_str());
    if (!surface) {
        return nullptr;
    }

    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    if (texture && mainColour) {
        *mainColour = mainColourOf(surface);
    }

    SDL_DestroySurface(surface);
    if (texture) {
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    }

    return texture;
}

SDL_FColor colour(int red, int green, int blue, float alpha = 1.0f) {
    return {static_cast<float>(red) / 255.0f, static_cast<float>(green) / 255.0f,
            static_cast<float>(blue) / 255.0f, alpha};
}

// Every PNG and BMP picture in the folder, in name order.
std::vector<std::filesystem::path> picturesIn(const std::filesystem::path& folder) {
    std::vector<std::filesystem::path> pictures;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(folder, error)) {
        std::string extension = entry.path().extension().string();
        std::transform(
            extension.begin(), extension.end(), extension.begin(),
            [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
        if (entry.is_regular_file() && (extension == ".png" || extension == ".bmp")) {
            pictures.push_back(entry.path());
        }
    }
    std::sort(pictures.begin(), pictures.end());
    return pictures;
}

// How far apart two hues are on the colour wheel, in degrees.
float hueDistance(float first, float second) {
    const float apart = std::fabs(first - second);
    return std::fmin(apart, 360 - apart);
}

// The picture in the folder whose colour is nearest to the given one, or null if
// there is none.
SDL_Texture* loadNearestInColour(SDL_Renderer* renderer, const std::filesystem::path& folder,
                                 const MainColour& wanted) {
    SDL_Texture* nearest = nullptr;
    float nearestDistance = 0;

    for (const std::filesystem::path& path : picturesIn(folder)) {
        MainColour colour;
        SDL_Texture* picture = loadPicture(renderer, path, &colour);
        if (!picture) {
            continue;
        }

        const float distance = hueDistance(colour.hue, wanted.hue);
        if (nearest && distance >= nearestDistance) {
            SDL_DestroyTexture(picture);
            continue;
        }

        SDL_DestroyTexture(nearest);
        nearest = picture;
        nearestDistance = distance;
    }

    return nearest;
}

} // namespace

LauncherArt::LauncherArt(SDL_Renderer* renderer, const std::filesystem::path& background,
                         const std::filesystem::path& communityBackgrounds,
                         const std::filesystem::path& themeFolder)
    : renderer_(renderer), background_(loadPicture(renderer, background, &mainColour_)),
      community_(loadNearestInColour(renderer, communityBackgrounds, mainColour_)),
      characters_(loadPicture(renderer, themeFolder / "characters.png")) {}

LauncherArt::~LauncherArt() {
    SDL_DestroyTexture(background_);
    SDL_DestroyTexture(community_);
    SDL_DestroyTexture(characters_);
}

void LauncherArt::draw(float width, float height) {
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    if (background_) {
        // Fill the window, cutting off what does not fit.
        float pictureWidth = 0;
        float pictureHeight = 0;
        SDL_GetTextureSize(background_, &pictureWidth, &pictureHeight);
        const float scale = std::fmax(width / pictureWidth, height / pictureHeight);
        const SDL_FRect place = {(width - pictureWidth * scale) / 2,
                                 (height - pictureHeight * scale) / 2, pictureWidth * scale,
                                 pictureHeight * scale};
        SDL_RenderTexture(renderer_, background_, nullptr, &place);
    } else {
        drawSky(width, height);
        drawStreaks(width, height);
        const float unit = height / 720.0f;
        drawSnowflake(width * 0.30f, height * 0.53f, 70 * unit, 0.22f);
        drawSnowflake(width * 0.55f, height * 0.12f, 45 * unit, 0.12f);
        drawSnowflake(width * 0.45f, height * 0.85f, 38 * unit, 0.12f);
        drawSnowflake(width * 0.08f, height * 0.30f, 30 * unit, 0.10f);
        drawSnowflake(width * 0.92f, height * 0.62f, 55 * unit, 0.10f);
    }

    if (characters_) {
        // Standing on the bottom edge, three quarters of the window high.
        float pictureWidth = 0;
        float pictureHeight = 0;
        SDL_GetTextureSize(characters_, &pictureWidth, &pictureHeight);
        const float scale = height * 0.75f / pictureHeight;
        const SDL_FRect place = {width - pictureWidth * scale, height - pictureHeight * scale,
                                 pictureWidth * scale, pictureHeight * scale};
        SDL_RenderTexture(renderer_, characters_, nullptr, &place);
    }
}

void LauncherArt::drawCommunity(float width, float height, float barHeight) {
    if (!community_) {
        draw(width, height);
        return;
    }

    // Fill the space below the bar. The picture's dark top edge meets the bar; what
    // does not fit is cut off at the bottom, or equally at both sides.
    float pictureWidth = 0;
    float pictureHeight = 0;
    SDL_GetTextureSize(community_, &pictureWidth, &pictureHeight);
    const float scale = std::fmax(width / pictureWidth, (height - barHeight) / pictureHeight);
    const SDL_FRect place = {(width - pictureWidth * scale) / 2, barHeight, pictureWidth * scale,
                             pictureHeight * scale};
    SDL_RenderTexture(renderer_, community_, nullptr, &place);
}

// Deep orange at the top left to bright yellow-orange at the bottom right.
void LauncherArt::drawSky(float width, float height) {
    const SDL_FColor topLeft = colour(232, 96, 8);
    const SDL_FColor topRight = colour(255, 150, 20);
    const SDL_FColor bottomLeft = colour(250, 128, 10);
    const SDL_FColor bottomRight = colour(255, 186, 40);
    const SDL_Vertex corners[4] = {{{0, 0}, topLeft, {0, 0}},
                                   {{width, 0}, topRight, {0, 0}},
                                   {{0, height}, bottomLeft, {0, 0}},
                                   {{width, height}, bottomRight, {0, 0}}};
    const int triangles[6] = {0, 1, 2, 1, 3, 2};
    SDL_RenderGeometry(renderer_, nullptr, corners, 4, triangles, 6);
}

// Soft diagonal bands of light, brightest in their middle.
void LauncherArt::drawStreaks(float width, float height) {
    struct Streak {
        float start; // Where it meets the top edge, as a share of the width.
        float wide;  // How wide it is, as a share of the width.
        float alpha;
    };

    const Streak streaks[] = {{0.05f, 0.10f, 0.10f},
                              {0.30f, 0.05f, 0.12f},
                              {0.52f, 0.16f, 0.08f},
                              {0.78f, 0.07f, 0.14f},
                              {0.95f, 0.12f, 0.08f}};
    const float slant = height * 0.6f; // How far left a streak runs from top to bottom.
    for (const Streak& streak : streaks) {
        const float top = width * streak.start; // Its left side, along the top edge.
        const float bottom = top - slant;       // Its left side, along the bottom edge.
        const float half = width * streak.wide / 2;
        const SDL_FColor clear = colour(255, 240, 200, 0.0f);
        const SDL_FColor bright = colour(255, 240, 200, streak.alpha);

        // Three columns of corners: clear edge, bright middle, clear edge.
        const SDL_Vertex corners[6] = {{{top, 0}, clear, {0, 0}},
                                       {{top + half, 0}, bright, {0, 0}},
                                       {{top + 2 * half, 0}, clear, {0, 0}},
                                       {{bottom, height}, clear, {0, 0}},
                                       {{bottom + half, height}, bright, {0, 0}},
                                       {{bottom + 2 * half, height}, clear, {0, 0}}};
        const int triangles[12] = {0, 1, 3, 1, 4, 3, 1, 2, 4, 2, 5, 4};
        SDL_RenderGeometry(renderer_, nullptr, corners, 6, triangles, 12);
    }
}

// Six arms, each with two pairs of side branches.
void LauncherArt::drawSnowflake(float x, float y, float size, float alpha) {
    SDL_SetRenderDrawColorFloat(renderer_, 0.55f, 0.18f, 0.0f, alpha);
    auto line = [this](float x1, float y1, float x2, float y2) {
        // Three lines side by side, so the snowflake is not hair-thin.
        for (float shift = -1; shift <= 1; ++shift) {
            SDL_RenderLine(renderer_, x1 + shift, y1, x2 + shift, y2);
            SDL_RenderLine(renderer_, x1, y1 + shift, x2, y2 + shift);
        }
    };

    for (int arm = 0; arm < 6; ++arm) {
        const float angle = static_cast<float>(arm) * std::numbers::pi_v<float> / 3;
        const float dx = std::cos(angle);
        const float dy = std::sin(angle);
        line(x, y, x + dx * size, y + dy * size);

        for (float along : {0.45f, 0.75f}) {
            const float bx = x + dx * size * along;
            const float by = y + dy * size * along;
            const float branch = size * (0.85f - along) * 0.8f;
            for (float side : {-1.0f, 1.0f}) {
                const float branchAngle = angle + side * std::numbers::pi_v<float> / 4;
                line(bx, by, bx + std::cos(branchAngle) * branch,
                     by + std::sin(branchAngle) * branch);
            }
        }
    }
}

std::filesystem::path nextBackground(const std::filesystem::path& themeFolder,
                                     const std::filesystem::path& shippedBackgrounds,
                                     const std::filesystem::path& stateFile) {
    std::vector<std::filesystem::path> pictures = picturesIn(themeFolder / "backgrounds");
    if (std::filesystem::exists(themeFolder / "background.png")) {
        pictures.push_back(themeFolder / "background.png");
    }
    if (pictures.empty()) {
        pictures = picturesIn(shippedBackgrounds);
    }
    if (pictures.empty()) {
        return {};
    }

    // Take the one the state file says is next, and note the one after it.
    std::size_t next = 0;
    if (const std::optional<core::SettingsFile> state = core::SettingsFile::read(stateFile)) {
        const double saved = state->number("launcher.next_background").value_or(0);
        next = static_cast<std::size_t>(std::max(saved, 0.0));
    }
    next %= pictures.size();
    std::error_code error;
    std::filesystem::create_directories(stateFile.parent_path(), error);
    std::ofstream out(stateFile, std::ios::binary);
    out << "# The launcher's own notes. It changes this file itself.\n"
        << "[launcher]\n"
        << "# Which background picture shows next.\n"
        << "next_background = " << (next + 1) % pictures.size() << "\n";
    return pictures[next];
}

} // namespace retricky::launcher
