#include "game_window.h"

#include "game_input.h"

#include "retricky/core/log.h"

#include <SDL3/SDL.h>

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <thread>

namespace game_window {

namespace {

// The game draws at 640 x 480; the window starts at twice that.
constexpr int kGameWidth = 640;
constexpr int kGameHeight = 480;
constexpr int kStartScale = 2;

// Textures not used for this many frames are removed from the GPU.
constexpr std::uint64_t kTextureUnusedFrames = 300;

struct Batch {
    std::shared_ptr<const TextureImage> texture;
    std::vector<Vertex> triangles;
    bool coversScreen = false; // The texture alone, over the whole screen.
};

// What one frame shows.
struct Frame {
    std::uint32_t clearColour = 0xFF000000;
    std::vector<Batch> batches;
};

std::mutex mutex;
std::condition_variable frameReady;
std::condition_variable frameShown;
Frame drawing;  // Being drawn by the game.
Frame finished; // Handed to the window thread.
bool hasFinishedFrame = false;
std::uint64_t framesShown = 0;
bool windowFailed = false;
std::once_flag startOnce;

// GPU copies of textures, owned by the window thread.
struct UploadedTexture {
    std::shared_ptr<const TextureImage> image; // Keeps the key alive.
    SDL_Texture* texture = nullptr;
    std::uint64_t lastUsedFrame = 0;
};
std::map<const TextureImage*, UploadedTexture> uploadedTextures;

void quit() {
    retricky::core::logInfo("window", "Window closed, quitting");
    SDL_Quit();
    // The game's threads are still running and may hold locks, so end at once
    // rather than running global destructors.
    std::_Exit(0);
}

SDL_Texture* uploadTexture(SDL_Renderer* renderer, const std::shared_ptr<const TextureImage>& image,
                           std::uint64_t frameNumber) {
    auto found = uploadedTextures.find(image.get());
    if (found == uploadedTextures.end()) {
        SDL_Texture* texture =
            SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                              static_cast<int>(image->width), static_cast<int>(image->height));
        if (texture == nullptr) {
            return nullptr;
        }
        SDL_UpdateTexture(texture, nullptr, image->pixels.data(),
                          static_cast<int>(image->width * 4));
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        found = uploadedTextures.emplace(image.get(), UploadedTexture{image, texture, 0}).first;
    }
    found->second.lastUsedFrame = frameNumber;
    return found->second.texture;
}

// Full-screen pictures (video frames) change every frame, so they share one
// GPU texture instead of filling the texture cache.
void showFullScreen(SDL_Renderer* renderer, const std::shared_ptr<const TextureImage>& picture) {
    static SDL_Texture* texture = nullptr;
    static std::shared_ptr<const TextureImage> uploaded;
    if (!picture) {
        return;
    }
    if (texture == nullptr || texture->w != static_cast<int>(picture->width) ||
        texture->h != static_cast<int>(picture->height)) {
        SDL_DestroyTexture(texture);
        texture =
            SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                              static_cast<int>(picture->width), static_cast<int>(picture->height));
        uploaded = nullptr;
        if (texture == nullptr) {
            return;
        }
    }
    if (uploaded != picture) {
        SDL_UpdateTexture(texture, nullptr, picture->pixels.data(),
                          static_cast<int>(picture->width * 4));
        uploaded = picture;
    }
    // Drawn as a rectangle: the software renderer cannot draw triangles this large.
    SDL_RenderTexture(renderer, texture, nullptr, nullptr);
}

void removeUnusedTextures(std::uint64_t frameNumber) {
    for (auto entry = uploadedTextures.begin(); entry != uploadedTextures.end();) {
        if (frameNumber - entry->second.lastUsedFrame > kTextureUnusedFrames) {
            SDL_DestroyTexture(entry->second.texture);
            entry = uploadedTextures.erase(entry);
        } else {
            ++entry;
        }
    }
}

SDL_FColor toFColor(std::uint32_t argb) {
    return SDL_FColor{static_cast<float>((argb >> 16) & 0xFF) / 255.0f,
                      static_cast<float>((argb >> 8) & 0xFF) / 255.0f,
                      static_cast<float>(argb & 0xFF) / 255.0f,
                      static_cast<float>(argb >> 24) / 255.0f};
}

// For testing: with the environment variable RETRICKY_SCREENSHOT_FRAME set to
// a frame number, that frame is saved as screenshot.bmp in the current folder.
void saveScreenshotIfAsked(SDL_Renderer* renderer, std::uint64_t frameNumber) {
    static const char* wanted = SDL_getenv("RETRICKY_SCREENSHOT_FRAME");
    if (wanted == nullptr || std::strtoull(wanted, nullptr, 10) != frameNumber) {
        return;
    }
    if (SDL_Surface* picture = SDL_RenderReadPixels(renderer, nullptr)) {
        SDL_SaveBMP(picture, "screenshot.bmp");
        SDL_DestroySurface(picture);
        retricky::core::logInfo("window", "Saved frame " + std::to_string(frameNumber) +
                                              " as screenshot.bmp");
    }
}

void showFrame(SDL_Renderer* renderer, const Frame& frame, std::uint64_t frameNumber) {
    const std::uint32_t colour = frame.clearColour;
    SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(colour >> 16),
                           static_cast<Uint8>(colour >> 8), static_cast<Uint8>(colour), 255);
    SDL_RenderClear(renderer);

    std::vector<SDL_Vertex> vertices;
    for (const Batch& batch : frame.batches) {
        if (batch.coversScreen) {
            showFullScreen(renderer, batch.texture);
            continue;
        }
        SDL_Texture* texture =
            batch.texture ? uploadTexture(renderer, batch.texture, frameNumber) : nullptr;
        vertices.clear();
        for (const Vertex& vertex : batch.triangles) {
            vertices.push_back(SDL_Vertex{SDL_FPoint{vertex.x, vertex.y}, toFColor(vertex.colour),
                                          SDL_FPoint{vertex.u, vertex.v}});
        }
        SDL_RenderGeometry(renderer, texture, vertices.data(), static_cast<int>(vertices.size()),
                           nullptr, 0);
    }
    saveScreenshotIfAsked(renderer, frameNumber);
    SDL_RenderPresent(renderer);
    removeUnusedTextures(frameNumber);
}

// The window thread: opens the window, then shows each frame the game hands
// over and handles events until the window is closed.
void runWindow() {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_Init(SDL_INIT_VIDEO) ||
        !SDL_CreateWindowAndRenderer("ReTricky", kGameWidth * kStartScale,
                                     kGameHeight * kStartScale, SDL_WINDOW_RESIZABLE, &window,
                                     &renderer)) {
        retricky::core::logError("window",
                                 std::string("Could not open the window: ") + SDL_GetError());
        std::lock_guard lock(mutex);
        windowFailed = true;
        frameShown.notify_all();
        return;
    }
    // Show at most one frame per screen refresh, like the Xbox did.
    SDL_SetRenderVSync(renderer, 1);
    // Keep the game's 4:3 picture whatever the window size, with black bars.
    SDL_SetRenderLogicalPresentation(renderer, kGameWidth, kGameHeight,
                                     SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    game_input::start();
    retricky::core::logInfo("window", std::string("Window open, drawing with ") +
                                          SDL_GetRendererName(renderer));

    Frame frame;
    std::uint64_t frameNumber = 0;
    for (;;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                quit();
            }
            game_input::handleEvent(event);
        }
        game_input::update();
        {
            // Wait briefly for a new frame, so events are still handled while
            // the game is busy (loading, for example).
            std::unique_lock lock(mutex);
            frameReady.wait_for(lock, std::chrono::milliseconds(16),
                                [] { return hasFinishedFrame; });
            if (hasFinishedFrame) {
                frame = std::move(finished);
                finished = {};
                hasFinishedFrame = false;
            }
        }
        showFrame(renderer, frame, ++frameNumber);
        {
            std::lock_guard lock(mutex);
            ++framesShown;
        }
        frameShown.notify_all();
    }
}

void startWindowThread() {
    std::call_once(startOnce, [] { std::thread(runWindow).detach(); });
}

} // namespace

void clear(std::uint32_t argbColour) {
    startWindowThread();
    std::lock_guard lock(mutex);
    drawing.clearColour = argbColour;
    drawing.batches.clear();
}

void drawTriangles(std::shared_ptr<const TextureImage> texture, std::vector<Vertex> triangles) {
    startWindowThread();
    std::lock_guard lock(mutex);
    // Join consecutive draws with the same texture into one batch.
    if (!drawing.batches.empty() && drawing.batches.back().texture == texture) {
        auto& existing = drawing.batches.back().triangles;
        existing.insert(existing.end(), triangles.begin(), triangles.end());
        return;
    }
    drawing.batches.push_back(Batch{std::move(texture), std::move(triangles)});
}

void drawFullScreen(std::shared_ptr<const TextureImage> picture) {
    startWindowThread();
    std::lock_guard lock(mutex);
    drawing.batches.push_back(Batch{std::move(picture), {}, true});
}

void present() {
    startWindowThread();
    std::unique_lock lock(mutex);
    finished = std::move(drawing);
    drawing = {};
    drawing.clearColour = finished.clearColour;
    hasFinishedFrame = true;
    frameReady.notify_one();
    // Wait until the window has shown it. The time limit keeps the game going
    // if the window cannot keep up (or failed to open).
    const std::uint64_t shownBefore = framesShown;
    frameShown.wait_for(lock, std::chrono::milliseconds(100),
                        [&] { return windowFailed || framesShown > shownBefore + 1; });
}

} // namespace game_window
