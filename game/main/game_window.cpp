#include "game_window.h"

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

// The game draws at 640 x 480; the window starts at twice that.
constexpr int kGameWidth = 640;
constexpr int kGameHeight = 480;
constexpr int kStartScale = 2;

// What one frame shows. Only a colour for now.
struct Frame {
    std::uint32_t clearColour = 0xFF000000;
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

void quit() {
    retricky::core::logInfo("window", "Window closed, quitting");
    SDL_Quit();
    // The game's threads are still running and may hold locks, so end at once
    // rather than running global destructors.
    std::_Exit(0);
}

void showFrame(SDL_Renderer* renderer, const Frame& frame) {
    const std::uint32_t colour = frame.clearColour;
    SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(colour >> 16),
                           static_cast<Uint8>(colour >> 8), static_cast<Uint8>(colour), 255);
    SDL_RenderClear(renderer);
    SDL_RenderPresent(renderer);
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
    retricky::core::logInfo("window", std::string("Window open, drawing with ") +
                                          SDL_GetRendererName(renderer));

    Frame frame;
    for (;;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                quit();
            }
        }
        {
            // Wait briefly for a new frame, so events are still handled while
            // the game is busy (loading, for example).
            std::unique_lock lock(mutex);
            frameReady.wait_for(lock, std::chrono::milliseconds(16),
                                [] { return hasFinishedFrame; });
            if (hasFinishedFrame) {
                frame = finished;
                hasFinishedFrame = false;
            }
        }
        showFrame(renderer, frame);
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
}

void present() {
    startWindowThread();
    std::unique_lock lock(mutex);
    finished = drawing;
    hasFinishedFrame = true;
    frameReady.notify_one();
    // Wait until the window has shown it. The time limit keeps the game going
    // if the window cannot keep up (or failed to open).
    const std::uint64_t shownBefore = framesShown;
    frameShown.wait_for(lock, std::chrono::milliseconds(100),
                        [&] { return windowFailed || framesShown > shownBefore + 1; });
}

} // namespace game_window
