#include "game_window.h"

#include "frame_drawer.h"
#include "game_input.h"

#include "retricky/core/log.h"

#include <SDL3/SDL.h>

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>

namespace game_window {

namespace {

// The window starts at twice the game's picture size.
constexpr int kStartScale = 2;

std::mutex mutex;
std::condition_variable frameReady;
std::condition_variable frameShown;
Frame drawing;  // Being drawn by the game.
Frame finished; // Handed to the window thread.
bool hasFinishedFrame = false;
std::uint64_t framesShown = 0;
bool windowFailed = false;
std::once_flag startOnce;

void quit() {
    retricky::core::logInfo("window", "Window closed, quitting");
    SDL_Quit();
    // The game's threads are still running and may hold locks, so end at once
    // rather than running global destructors.
    std::_Exit(0);
}

// For testing: with the environment variable RETRICKY_SCREENSHOT_FRAME set to
// a frame number, that frame is saved as screenshot.bmp in the current folder.
const char* screenshotFileFor(std::uint64_t frameNumber) {
    static const char* wanted = SDL_getenv("RETRICKY_SCREENSHOT_FRAME");
    if (wanted == nullptr || std::strtoull(wanted, nullptr, 10) != frameNumber) {
        return nullptr;
    }
    retricky::core::logInfo("window",
                            "Saving frame " + std::to_string(frameNumber) + " as screenshot.bmp");
    return "screenshot.bmp";
}

void windowFailedToOpen(const std::string& reason) {
    retricky::core::logError("window", "Could not open the window: " + reason);
    std::lock_guard lock(mutex);
    windowFailed = true;
    frameShown.notify_all();
}

// The window thread: opens the window, then shows each frame the game hands
// over and handles events until the window is closed.
void runWindow() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        windowFailedToOpen(SDL_GetError());
        return;
    }
    SDL_Window* window = SDL_CreateWindow("ReTricky", kGameWidth * kStartScale,
                                          kGameHeight * kStartScale, SDL_WINDOW_RESIZABLE);
    if (window == nullptr) {
        windowFailedToOpen(SDL_GetError());
        return;
    }
    // The GPU if possible; SDL's simple renderer (no depth buffer) if not.
    std::unique_ptr<FrameDrawer> drawer = createGpuDrawer(window);
    if (!drawer) {
        drawer = createSoftwareDrawer(window);
    }
    if (!drawer) {
        windowFailedToOpen("no way to draw in it");
        return;
    }
    game_input::start();
    retricky::core::logInfo("window",
                            std::string("Window open, drawing with ") + drawer->description());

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
        ++frameNumber;
        drawer->draw(frame, frameNumber, screenshotFileFor(frameNumber));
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

void clearDepth() {
    startWindowThread();
    std::lock_guard lock(mutex);
    Batch batch;
    batch.kind = Batch::Kind::kClearDepth;
    drawing.batches.push_back(std::move(batch));
}

bool DrawSettings::operator==(const DrawSettings& other) const {
    for (int stage = 0; stage < kTextureStages; ++stage) {
        if (textures[stage] != other.textures[stage]) {
            return false;
        }
    }
    const bool samePixelShader =
        pixelShader == other.pixelShader ||
        (pixelShader && other.pixelShader && *pixelShader == *other.pixelShader);
    return samePixelShader && states == other.states;
}

void drawTriangles(const DrawSettings& settings, std::vector<Vertex> triangles) {
    startWindowThread();
    std::lock_guard lock(mutex);
    // Join consecutive draws drawn the same way into one batch.
    if (!drawing.batches.empty()) {
        Batch& last = drawing.batches.back();
        if (last.kind == Batch::Kind::kTriangles && last.settings == settings) {
            last.triangles.insert(last.triangles.end(), triangles.begin(), triangles.end());
            return;
        }
    }
    Batch batch;
    batch.settings = settings;
    batch.triangles = std::move(triangles);
    drawing.batches.push_back(std::move(batch));
}

void drawFullScreen(std::shared_ptr<const TextureImage> picture) {
    startWindowThread();
    std::lock_guard lock(mutex);
    Batch batch;
    batch.kind = Batch::Kind::kFullScreen;
    batch.settings.textures[0] = std::move(picture);
    drawing.batches.push_back(std::move(batch));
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
