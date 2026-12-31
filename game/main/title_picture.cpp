// See title_picture.h.

#include "title_picture.h"

#include "texture_decoder.h"

#include "retricky/core/log.h"
#include "retricky/settings/game_settings.h"
#include "retricky/settings/players_files.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <future>
#include <mutex>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace title_picture {

namespace {

using game_window::TextureImage;

// The widest and highest texture that every graphics card can use.
constexpr int kLargestTexture = 16384;

std::string utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

// Multiplies a pixel's colours by its alpha. See-through pixels can have any
// colour in a file, which would otherwise show along the edges of a shape.
std::uint32_t multipliedByAlpha(std::uint32_t pixel) {
    const std::uint32_t alpha = pixel >> 24;
    std::uint32_t result = alpha << 24;
    for (int shift = 0; shift < 24; shift += 8) {
        result |= (((pixel >> shift) & 0xFF) * alpha + 127) / 255 << shift;
    }
    return result;
}

// The average of four pixels.
std::uint32_t average(const std::array<std::uint32_t, 4>& pixels) {
    std::uint32_t result = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        std::uint32_t sum = 2; // Rounds to the nearest.
        for (const std::uint32_t pixel : pixels) {
            sum += (pixel >> shift) & 0xFF;
        }
        result |= (sum / 4) << shift;
    }
    return result;
}

// Adds mip levels, so that a picture larger than the screen stays smooth.
void addSmallerLevels(TextureImage& image) {
    constexpr std::uint32_t kLevels = 4;
    std::uint32_t width = image.width;
    std::uint32_t height = image.height;
    image.smallerLevels.reserve(kLevels - 1); // So that larger stays where it is.
    const std::vector<std::uint32_t>* larger = &image.pixels;

    while (image.levels < kLevels && width > 1 && height > 1) {
        const std::size_t largerWidth = width;
        width /= 2;
        height /= 2;

        std::vector<std::uint32_t> level(static_cast<std::size_t>(width) * height);
        for (std::size_t y = 0; y < height; ++y) {
            for (std::size_t x = 0; x < width; ++x) {
                const std::uint32_t* corner = larger->data() + 2 * y * largerWidth + 2 * x;
                level[y * width + x] =
                    average({corner[0], corner[1], corner[largerWidth], corner[largerWidth + 1]});
            }
        }

        image.smallerLevels.push_back(std::move(level));
        larger = &image.smallerLevels.back();
        ++image.levels;
    }
}

// The part of a picture that starts at the column left. The picture has RGBA
// pixels, a byte each.
std::shared_ptr<TextureImage> cutOut(const SDL_Surface& picture, int left, int width) {
    auto image = std::make_shared<TextureImage>();
    image->width = static_cast<std::uint32_t>(width);
    image->height = static_cast<std::uint32_t>(picture.h);
    image->redrawn = true;
    image->pixels.reserve(static_cast<std::size_t>(width) * image->height);

    for (int y = 0; y < picture.h; ++y) {
        const auto* line = static_cast<const std::uint8_t*>(picture.pixels) +
                           static_cast<std::ptrdiff_t>(y) * picture.pitch;
        for (int x = left; x < left + width; ++x) {
            const std::uint8_t* rgba = line + static_cast<std::ptrdiff_t>(x) * 4;
            image->pixels.push_back(
                multipliedByAlpha(std::uint32_t{rgba[0]} | std::uint32_t{rgba[1]} << 8 |
                                  std::uint32_t{rgba[2]} << 16 | std::uint32_t{rgba[3]} << 24));
        }
    }

    addSmallerLevels(*image);
    return image;
}

using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;

constexpr float kShape = kWidth / kHeight;

bool hasTemplateShape(const SDL_Surface& picture) {
    constexpr float kCloseEnough = 0.01f;
    const float shape = static_cast<float>(picture.w) / static_cast<float>(picture.h);
    return std::abs(shape / kShape - 1) <= kCloseEnough;
}

// Makes the space around a picture black, as solid as the picture's nearest edge:
// a see-through logo gets no black box around it. Pixels are RGBA, a byte each.
void fillAround(SDL_Surface& canvas, const SDL_Rect& picture) {
    const auto alphaAt = [&canvas](int x, int y) -> std::uint8_t& {
        return static_cast<std::uint8_t*>(
            canvas.pixels)[static_cast<std::ptrdiff_t>(y) * canvas.pitch +
                           static_cast<std::ptrdiff_t>(x) * 4 + 3];
    };

    const int left = std::max(picture.x, 0);
    const int right = std::min(picture.x + picture.w, canvas.w) - 1;
    const int top = std::max(picture.y, 0);
    const int bottom = std::min(picture.y + picture.h, canvas.h) - 1;
    for (int y = 0; y < canvas.h; ++y) {
        for (int x = 0; x < canvas.w; ++x) {
            const int nearestX = std::clamp(x, left, right);
            const int nearestY = std::clamp(y, top, bottom);
            if (nearestX != x || nearestY != y) {
                alphaAt(x, y) = alphaAt(nearestX, nearestY);
            }
        }
    }
}

// Puts a picture of any other shape on a canvas in the template's shape, in the
// middle and as high as a screen shows, so that a 16:9 picture fills a 16:9 screen.
Surface onTemplateShape(SDL_Surface& picture) {
    // How much of kHeight the picture takes. A little more than a screen shows, as
    // the doors lean and are wider at the bottom of the screen than at the top.
    constexpr float kPictureHeight = 520.0f / kHeight;
    constexpr float kMostHeight = kHeight * 4; // The template's.
    const float height =
        std::min(std::round(static_cast<float>(picture.h) / kPictureHeight), kMostHeight);
    Surface canvas(SDL_CreateSurface(static_cast<int>(std::round(height * kShape)),
                                     static_cast<int>(height), SDL_PIXELFORMAT_RGBA32),
                   SDL_DestroySurface);
    if (!canvas) {
        return canvas;
    }

    SDL_Rect place;
    place.h = std::max(1, static_cast<int>(std::round(height * kPictureHeight)));
    place.w = std::max(
        1, static_cast<int>(std::round(static_cast<float>(place.h) * static_cast<float>(picture.w) /
                                       static_cast<float>(picture.h))));
    place.x = (canvas->w - place.w) / 2;
    place.y = (canvas->h - place.h) / 2;
    SDL_SetSurfaceBlendMode(&picture, SDL_BLENDMODE_NONE);

    if (!SDL_BlitSurfaceScaled(&picture, nullptr, canvas.get(), &place, SDL_SCALEMODE_LINEAR)) {
        return {nullptr, SDL_DestroySurface};
    }

    fillAround(*canvas, place);
    return canvas;
}

// A file as it was when it was looked at.
struct FileVersion {
    std::filesystem::path path;
    std::filesystem::file_time_type saved;

    bool operator==(const FileVersion&) const = default;
};

std::filesystem::path pictureFolder;
std::string turn; // The picture whose turn it is.
std::mutex choiceMutex;
std::string chosen;                // Set on the window's thread, read on the one that draws.
std::optional<FileVersion> newest; // The last version whose reading was started.
std::future<std::optional<Halves>> reading;
std::optional<Halves> shown;
std::chrono::steady_clock::time_point nextLook;

std::optional<FileVersion> findFile() {
    namespace settings = retricky::settings;
    std::string choice;
    {
        std::lock_guard lock(choiceMutex);
        choice = chosen;
    }
    if (choice == settings::kTitleArtworkInRotation) {
        choice = turn;
    }
    const std::optional<std::string> name =
        settings::titlePictureFor(choice, settings::titlePicturesIn(pictureFolder));
    if (!name) {
        return std::nullopt;
    }

    const std::filesystem::path path =
        pictureFolder / std::filesystem::path(std::u8string(name->begin(), name->end()));
    std::error_code missing;
    const auto saved = std::filesystem::last_write_time(path, missing);
    if (missing) {
        return std::nullopt;
    }
    return FileVersion{path, saved};
}

void startReading(const std::filesystem::path& file) {
    auto result = std::make_shared<std::promise<std::optional<Halves>>>();
    reading = result->get_future();
    texture_decoder::runLater([result, file] { result->set_value(read(file)); });
}

} // namespace

void setFolder(const std::filesystem::path& folder) {
    pictureFolder = folder;
}

void setTurn(const std::string& picture) {
    turn = picture;
}

void setChoice(const std::string& titleArtwork) {
    std::lock_guard lock(choiceMutex);
    chosen = titleArtwork;
}

std::optional<Halves> read(const std::filesystem::path& file) {
    const auto notUsed = [&file](const std::string& why) {
        retricky::core::logWarning("title", "Not using " + utf8(file) + ": " + why);
        return std::nullopt;
    };

    const Surface loaded(SDL_LoadPNG(utf8(file).c_str()), SDL_DestroySurface);
    Surface picture(loaded ? SDL_ConvertSurface(loaded.get(), SDL_PIXELFORMAT_RGBA32) : nullptr,
                    SDL_DestroySurface);
    if (!picture) {
        return notUsed(SDL_GetError());
    }

    const std::string size = std::to_string(picture->w) + " x " + std::to_string(picture->h);
    const int half = picture->w / 2;
    if (half < 1 || picture->w - half > kLargestTexture || picture->h > kLargestTexture) {
        return notUsed("it is " + size + " pixels, and can be at most " +
                       std::to_string(2 * kLargestTexture) + " x " +
                       std::to_string(kLargestTexture));
    }

    if (!hasTemplateShape(*picture)) {
        picture = onTemplateShape(*picture);
        if (!picture) {
            return notUsed(SDL_GetError());
        }
    }

    const int middle = picture->w / 2;
    Halves halves{cutOut(*picture, 0, middle), cutOut(*picture, middle, picture->w - middle)};
    retricky::core::logInfo("title", "Title picture: " + utf8(file) + ", " + size);
    return halves;
}

std::optional<Halves> current() {
    if (reading.valid()) {
        if (reading.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            return shown;
        }

        // A file that cannot be read may be half saved. The picture before it
        // stays until the file changes again.
        if (std::optional<Halves> done = reading.get()) {
            shown = std::move(done);
        }
    }

    const auto now = std::chrono::steady_clock::now();
    if (now >= nextLook) {
        nextLook = now + std::chrono::seconds(1);
        const std::optional<FileVersion> found = findFile();
        if (found != newest) {
            newest = found;

            if (found) {
                startReading(found->path);
            } else {
                shown.reset();
            }
        }
    }

    return shown;
}

} // namespace title_picture
