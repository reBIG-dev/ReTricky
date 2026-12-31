#include "rml_sdl_renderer.h"

#include "jpeg_picture.h"

#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/FileInterface.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string_view>
#include <system_error>
#include <utility>

namespace retricky::launcher {

RmlSdlRenderer::RmlSdlRenderer(SDL_Renderer* renderer, input::ButtonIcons& icons,
                               std::filesystem::path titlePictures, std::filesystem::path mods,
                               std::filesystem::path communityPictures,
                               std::filesystem::path playerPicture)
    : renderer_(renderer), icons_(icons), titlePictures_(std::move(titlePictures)),
      mods_(std::move(mods)), communityPictures_(std::move(communityPictures)),
      playerPicture_(std::move(playerPicture)),
      premultipliedBlend_(SDL_ComposeCustomBlendMode(
          SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD,
          SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD)) {}

void RmlSdlRenderer::beginFrame() {
    SDL_SetRenderDrawBlendMode(renderer_, premultipliedBlend_);
    scissorOn_ = false;
    SDL_SetRenderClipRect(renderer_, nullptr);
}

void RmlSdlRenderer::endFrame() {
    SDL_SetRenderClipRect(renderer_, nullptr);
}

Rml::CompiledGeometryHandle RmlSdlRenderer::CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                            Rml::Span<const int> indices) {
    auto geometry = std::make_unique<Geometry>();
    geometry->vertices.reserve(vertices.size());
    for (const Rml::Vertex& vertex : vertices) {
        SDL_Vertex out;
        out.position = {vertex.position.x, vertex.position.y};
        out.color = {vertex.colour.red / 255.0f, vertex.colour.green / 255.0f,
                     vertex.colour.blue / 255.0f, vertex.colour.alpha / 255.0f};
        out.tex_coord = {vertex.tex_coord.x, vertex.tex_coord.y};
        geometry->vertices.push_back(out);
    }
    geometry->indices.assign(indices.begin(), indices.end());
    return reinterpret_cast<Rml::CompiledGeometryHandle>(geometry.release());
}

// The corners of a whole picture drawn upright in its own colours, the way RmlUi draws an
// img: top left, top right, bottom right, bottom left.
static bool isWholePicture(const std::vector<SDL_Vertex>& corners) {
    if (corners.size() != 4) {
        return false;
    }

    const auto is = [&](std::size_t corner, float u, float v) {
        const SDL_Vertex& vertex = corners[corner];
        const SDL_FColor& colour = vertex.color;
        return vertex.tex_coord.x == u && vertex.tex_coord.y == v && colour.r == 1 &&
               colour.g == 1 && colour.b == 1 && colour.a == 1;
    };
    return is(0, 0, 0) && is(1, 1, 0) && is(2, 1, 1) && is(3, 0, 1) &&
           corners[0].position.x == corners[3].position.x &&
           corners[0].position.y == corners[1].position.y;
}

void RmlSdlRenderer::RenderGeometry(Rml::CompiledGeometryHandle handle, Rml::Vector2f translation,
                                    Rml::TextureHandle texture) {
    const Geometry& geometry = *reinterpret_cast<const Geometry*>(handle);
    moved_ = geometry.vertices;
    for (SDL_Vertex& vertex : moved_) {
        vertex.position.x += translation.x;
        vertex.position.y += translation.y;
    }

    // Without a graphics card, SDL leaves out large pictures drawn as triangles.
    if (texture && isWholePicture(moved_)) {
        const SDL_FPoint topLeft = moved_[0].position;
        const SDL_FPoint bottomRight = moved_[2].position;
        const SDL_FRect place{topLeft.x, topLeft.y, bottomRight.x - topLeft.x,
                              bottomRight.y - topLeft.y};
        SDL_RenderTexture(renderer_, reinterpret_cast<SDL_Texture*>(texture), nullptr, &place);
        return;
    }

    SDL_RenderGeometry(renderer_, reinterpret_cast<SDL_Texture*>(texture), moved_.data(),
                       static_cast<int>(moved_.size()), geometry.indices.data(),
                       static_cast<int>(geometry.indices.size()));
}

void RmlSdlRenderer::ReleaseGeometry(Rml::CompiledGeometryHandle handle) {
    delete reinterpret_cast<Geometry*>(handle);
}

// The icon in the middle of a picture that is 5 wide by 4 high, the shape of its
// place beside a control, so that wide ones like L1 fit in there too.
static SDL_Surface* inIconShape(SDL_Surface* icon) {
    const int fifths = std::max((icon->w + 4) / 5, (icon->h + 3) / 4);
    SDL_Surface* picture = SDL_CreateSurface(5 * fifths, 4 * fifths, SDL_PIXELFORMAT_RGBA32);
    if (picture != nullptr) {
        const SDL_Rect place{(picture->w - icon->w) / 2, (picture->h - icon->h) / 2, icon->w,
                             icon->h};
        SDL_SetSurfaceBlendMode(icon, SDL_BLENDMODE_NONE); // Copied, see-through parts too.
        SDL_BlitSurface(icon, nullptr, picture, &place);
    }
    return picture;
}

// The picture without its see-through edges, which would make the rest look small. The
// result is at least 16:9, the shape of the other pictures shown there, and takes the
// place of the picture it is given.
static SDL_Surface* withoutClearEdges(SDL_Surface* picture) {
    SDL_Surface* rgba =
        picture != nullptr ? SDL_ConvertSurface(picture, SDL_PIXELFORMAT_RGBA32) : nullptr;
    SDL_DestroySurface(picture);
    if (rgba == nullptr) {
        return nullptr;
    }

    constexpr std::uint8_t kClear = 8; // This much of a colour cannot be seen.
    int left = rgba->w;
    int right = 0; // Just past the last column with something in it.
    int top = rgba->h;
    int bottom = 0; // Just past the last such row.
    for (int y = 0; y < rgba->h; ++y) {
        const auto* row = static_cast<const std::uint8_t*>(rgba->pixels) + y * rgba->pitch;
        const auto visible = [row](int x) { return row[x * 4 + 3] > kClear; };
        int first = 0;
        while (first < rgba->w && !visible(first)) {
            ++first;
        }
        if (first == rgba->w) {
            continue; // Nothing in this row.
        }

        int last = rgba->w - 1;
        while (!visible(last)) {
            --last;
        }
        left = std::min(left, first);
        right = std::max(right, last + 1);
        top = std::min(top, y);
        bottom = y + 1;
    }
    if (left >= right) {
        return rgba; // Nothing in it can be seen.
    }

    const SDL_Rect part{left, top, right - left, bottom - top};
    const int width = std::max(part.w, part.h * 16 / 9);
    SDL_Surface* rest = SDL_CreateSurface(width, part.h, SDL_PIXELFORMAT_RGBA32);
    if (rest != nullptr) {
        const SDL_Rect place{(width - part.w) / 2, 0, part.w, part.h};
        SDL_SetSurfaceBlendMode(rgba, SDL_BLENDMODE_NONE); // Copied, see-through parts too.
        SDL_BlitSurface(rgba, &part, rest, &place);
    }
    SDL_DestroySurface(rgba);
    return rest;
}

// The picture, or a smaller copy in its place if it is wider than it is ever shown.
static SDL_Surface* noWiderThan(int widest, SDL_Surface* picture) {
    // Halved step by step: in one go, pixels would be skipped.
    while (picture != nullptr && picture->w > widest) {
        const int width = std::max(widest, picture->w / 2);
        const int height = std::max(1, picture->h * width / picture->w);
        SDL_Surface* smaller = SDL_ScaleSurface(picture, width, height, SDL_SCALEMODE_LINEAR);
        SDL_DestroySurface(picture);
        picture = smaller;
    }
    return picture;
}

// The whole picture in the middle of a card twice as wide as it is high, over a dark and
// blurred copy of itself. Takes the place of the picture it is given.
static SDL_Surface* onBlurredCard(SDL_Surface* picture) {
    constexpr SDL_Rect kCard{0, 0, 640, 320};
    if (picture == nullptr || picture->w >= picture->h * 9 / 5) {
        return picture; // Wide enough to fill the card by itself.
    }

    SDL_Surface* card = SDL_CreateSurface(kCard.w, kCard.h, SDL_PIXELFORMAT_RGBA32);
    // So small that only its colours are left. The card stretches it again.
    SDL_Surface* colours = noWiderThan(8, SDL_DuplicateSurface(picture));
    if (card != nullptr && colours != nullptr) {
        SDL_SetSurfaceColorMod(colours, 90, 90, 90);
        SDL_BlitSurfaceScaled(colours, nullptr, card, &kCard, SDL_SCALEMODE_LINEAR);

        // Made smaller step by step first, as in one go pixels would be skipped.
        const int width = std::max(1, picture->w * kCard.h / picture->h);
        const SDL_Rect place{(kCard.w - width) / 2, 0, width, kCard.h};
        picture = noWiderThan(width, picture);
        SDL_BlitSurfaceScaled(picture, nullptr, card, &place, SDL_SCALEMODE_LINEAR);
    }
    SDL_DestroySurface(colours);
    SDL_DestroySurface(picture);
    return card;
}

// The middle of the picture, with as much of it as fits in a shape so many times as wide as
// it is high. Takes the place of the picture it is given.
static SDL_Surface* middleOf(SDL_Surface* picture, float shape) {
    if (picture == nullptr) {
        return nullptr;
    }
    const auto width = static_cast<float>(picture->w);
    const auto height = static_cast<float>(picture->h);
    const int w = std::max(1, static_cast<int>(std::min(width, height * shape)));
    const int h = std::max(1, static_cast<int>(std::min(height, width / shape)));
    const SDL_Rect middle{(picture->w - w) / 2, (picture->h - h) / 2, w, h};
    SDL_Surface* part = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    if (part != nullptr) {
        SDL_SetSurfaceBlendMode(picture, SDL_BLENDMODE_NONE); // Copied, see-through parts too.
        SDL_BlitSurface(picture, &middle, part, nullptr);
    }
    SDL_DestroySurface(picture);
    return part;
}

// How much of a pixel is seen that is so far from the middle of a circle, from 0 to 1.
static float seenInCircle(float across, float down, float radius) {
    const float outside = std::sqrt(across * across + down * down) - radius + 0.5f;
    return 1.0f - std::clamp(outside, 0.0f, 1.0f);
}

// The picture as a circle, for a player. Takes the place of the picture it is given.
static SDL_Surface* asCircle(SDL_Surface* picture) {
    constexpr int kSide = 96;
    SDL_Surface* circle = noWiderThan(kSide, middleOf(picture, 1));
    if (circle == nullptr) {
        return nullptr;
    }
    const float radius = static_cast<float>(circle->w) / 2;
    for (int y = 0; y < circle->h; ++y) {
        auto* row = static_cast<std::uint8_t*>(circle->pixels) + y * circle->pitch;
        for (int x = 0; x < circle->w; ++x) {
            const float seen = seenInCircle(static_cast<float>(x) + 0.5f - radius,
                                            static_cast<float>(y) + 0.5f - radius, radius);
            std::uint8_t& alpha = row[x * 4 + 3];
            alpha = static_cast<std::uint8_t>(static_cast<float>(alpha) * seen);
        }
    }
    return circle;
}

// Makes the picture's top corners round, as those of the cards it is shown at the top of are.
// Takes the place of the picture it is given.
static SDL_Surface* withRoundTop(SDL_Surface* picture) {
    SDL_Surface* rgba =
        picture != nullptr ? SDL_ConvertSurface(picture, SDL_PIXELFORMAT_RGBA32) : nullptr;
    SDL_DestroySurface(picture);
    if (rgba == nullptr) {
        return nullptr;
    }

    const int radius = std::min(rgba->w / 40, rgba->h);
    for (int y = 0; y < radius; ++y) {
        auto* row = static_cast<std::uint8_t*>(rgba->pixels) + y * rgba->pitch;
        for (int x = 0; x < radius; ++x) {
            const float seen =
                seenInCircle(static_cast<float>(radius - x) - 0.5f,
                             static_cast<float>(radius - y) - 0.5f, static_cast<float>(radius));
            for (const int column : {x, rgba->w - 1 - x}) {
                std::uint8_t& alpha = row[column * 4 + 3];
                alpha = static_cast<std::uint8_t>(static_cast<float>(alpha) * seen);
            }
        }
    }
    return rgba;
}

// A picture from the web, a JPEG or a PNG. Null if it cannot be read.
static SDL_Surface* loadFromWeb(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file), {}};
    if (const std::optional<JpegPicture> jpeg = readJpeg(bytes)) {
        SDL_Surface* picture = SDL_CreateSurface(jpeg->width, jpeg->height, SDL_PIXELFORMAT_RGB24);
        for (int y = 0; picture != nullptr && y < jpeg->height; ++y) {
            const auto rowBytes = static_cast<std::ptrdiff_t>(jpeg->width) * 3;
            std::copy_n(jpeg->pixels.begin() + y * rowBytes, rowBytes,
                        static_cast<std::uint8_t*>(picture->pixels) + y * picture->pitch);
        }
        return picture;
    }
    return SDL_LoadSurface_IO(SDL_IOFromConstMem(bytes.data(), bytes.size()), true);
}

// Whether a file is a picture that can be read without filling the memory: a PNG says at its
// start how large it is, and a JPEG's size is checked by readJpeg.
static bool isReasonablePicture(const std::filesystem::path& path) {
    constexpr std::uintmax_t kLargestFile = std::uintmax_t{64} << 20;
    constexpr std::uint64_t kMostPixels = 40'000'000;
    constexpr std::array<std::uint8_t, 8> kPng = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    constexpr std::array<std::uint8_t, 2> kJpeg = {0xFF, 0xD8};

    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    std::array<std::uint8_t, 24> start{};
    std::ifstream file(path, std::ios::binary);
    file.read(reinterpret_cast<char*>(start.data()), start.size());
    if (error || size > kLargestFile || !file) {
        return false;
    }
    if (std::equal(kJpeg.begin(), kJpeg.end(), start.begin())) {
        return true;
    }

    const auto number = [&start](std::size_t at) {
        return std::uint64_t{start[at]} << 24 | std::uint64_t{start[at + 1]} << 16 |
               std::uint64_t{start[at + 2]} << 8 | std::uint64_t{start[at + 3]};
    };
    return std::equal(kPng.begin(), kPng.end(), start.begin()) &&
           number(16) * number(20) <= kMostPixels;
}

// The middle of a mod's picture, small. One that cannot be read is see-through.
static SDL_Surface* thumbnailOf(const std::filesystem::path& path) {
    constexpr int kWidest = 240;
    constexpr float kShape = 16.0f / 9.0f;
    SDL_Surface* picture = isReasonablePicture(path) ? loadFromWeb(path) : nullptr;
    if (picture == nullptr) {
        return SDL_CreateSurface(16, 9, SDL_PIXELFORMAT_RGBA32);
    }
    return noWiderThan(kWidest, middleOf(picture, kShape));
}

SDL_Surface* RmlSdlRenderer::loadPicture(const Rml::String& source) {
    constexpr std::string_view kIcon = "icon:";
    const std::size_t slash = source.find('/');
    if (source.rfind(kIcon, 0) == 0 && slash != Rml::String::npos) {
        SDL_Surface* icon = icons_.picture(source.substr(kIcon.size(), slash - kIcon.size()),
                                           source.substr(slash + 1));
        return icon != nullptr ? inIconShape(icon) : nullptr;
    }

    constexpr std::string_view kTitle = "title:";
    if (source.rfind(kTitle, 0) == 0) {
        const std::string name = source.substr(kTitle.size());
        const std::u8string path =
            (titlePictures_ / std::u8string(name.begin(), name.end())).u8string();
        SDL_Surface* picture = SDL_LoadSurface(std::string(path.begin(), path.end()).c_str());
        constexpr int kWidestTitle = 2048; // Beside the settings, on a 5120 x 1440 screen.
        return noWiderThan(kWidestTitle, withoutClearEdges(picture));
    }

    constexpr std::string_view kMod = "mod:";
    if (source.rfind(kMod, 0) == 0) {
        const std::string name = source.substr(kMod.size());
        return thumbnailOf(mods_ / std::u8string(name.begin(), name.end()));
    }

    if (source.rfind("avatar:", 0) == 0) {
        return asCircle(loadFromWeb(playerPicture_));
    }

    constexpr std::string_view kCommunity = "community:";
    if (source.rfind(kCommunity, 0) == 0) {
        constexpr int kWidestCard = 640;
        const std::string name = source.substr(kCommunity.size());
        SDL_Surface* picture = loadFromWeb(communityPictures_ / name);
        // Videos and pictures fill the place at the top of their card (ui/launcher.rcss).
        constexpr float kFeedShape = 238.0f / 126.0f;
        picture = name.starts_with("mod-") ? onBlurredCard(picture) : middleOf(picture, kFeedShape);
        return withRoundTop(noWiderThan(kWidestCard, picture));
    }

    // Read through RmlUi's file interface, so paths work the same as for the
    // screens' own files.
    Rml::FileInterface* files = Rml::GetFileInterface();
    const Rml::FileHandle file = files->Open(source);
    if (!file) {
        Rml::Log::Message(Rml::Log::LT_WARNING, "Could not open the picture %s", source.c_str());
        return nullptr;
    }
    const std::size_t length = files->Length(file);
    std::vector<Rml::byte> bytes(length);
    files->Read(bytes.data(), length, file);
    files->Close(file);

    // SDL reads BMP and PNG pictures.
    SDL_Surface* loaded = SDL_LoadSurface_IO(SDL_IOFromConstMem(bytes.data(), length), true);
    if (!loaded) {
        Rml::Log::Message(Rml::Log::LT_WARNING, "Could not read the picture %s: %s", source.c_str(),
                          SDL_GetError());
    }
    return loaded;
}

Rml::TextureHandle RmlSdlRenderer::LoadTexture(Rml::Vector2i& size, const Rml::String& source) {
    SDL_Surface* loaded = loadPicture(source);
    if (!loaded) {
        return {};
    }
    SDL_Surface* rgba = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(loaded);
    if (!rgba) {
        return {};
    }

    // Multiply each colour by its alpha, as RmlUi's own textures are.
    const auto width = static_cast<std::size_t>(rgba->w);
    std::vector<Rml::byte> pixels(width * static_cast<std::size_t>(rgba->h) * 4);
    for (int y = 0; y < rgba->h; ++y) {
        const auto* row = static_cast<const std::uint8_t*>(rgba->pixels) + y * rgba->pitch;
        Rml::byte* out = pixels.data() + static_cast<std::size_t>(y) * width * 4;
        for (int x = 0; x < rgba->w; ++x) {
            const std::uint8_t* pixel = row + x * 4;
            const unsigned alpha = pixel[3];
            out[x * 4 + 0] = static_cast<Rml::byte>(pixel[0] * alpha / 255);
            out[x * 4 + 1] = static_cast<Rml::byte>(pixel[1] * alpha / 255);
            out[x * 4 + 2] = static_cast<Rml::byte>(pixel[2] * alpha / 255);
            out[x * 4 + 3] = static_cast<Rml::byte>(alpha);
        }
    }

    size = {rgba->w, rgba->h};
    SDL_DestroySurface(rgba);
    return reinterpret_cast<Rml::TextureHandle>(textureFromPixels(pixels.data(), size));
}

Rml::TextureHandle RmlSdlRenderer::GenerateTexture(Rml::Span<const Rml::byte> pixels,
                                                   Rml::Vector2i size) {
    return reinterpret_cast<Rml::TextureHandle>(textureFromPixels(pixels.data(), size));
}

SDL_Texture* RmlSdlRenderer::textureFromPixels(const Rml::byte* pixels, Rml::Vector2i size) {
    SDL_Texture* texture = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_STATIC, size.x, size.y);
    if (!texture) {
        return nullptr;
    }
    SDL_UpdateTexture(texture, nullptr, pixels, size.x * 4);
    SDL_SetTextureBlendMode(texture, premultipliedBlend_);
    return texture;
}

void RmlSdlRenderer::ReleaseTexture(Rml::TextureHandle texture) {
    SDL_DestroyTexture(reinterpret_cast<SDL_Texture*>(texture));
}

void RmlSdlRenderer::EnableScissorRegion(bool enable) {
    scissorOn_ = enable;
    SDL_SetRenderClipRect(renderer_, enable ? &scissor_ : nullptr);
}

void RmlSdlRenderer::SetScissorRegion(Rml::Rectanglei region) {
    scissor_ = {region.Left(), region.Top(), region.Width(), region.Height()};
    if (scissorOn_) {
        SDL_SetRenderClipRect(renderer_, &scissor_);
    }
}

} // namespace retricky::launcher
