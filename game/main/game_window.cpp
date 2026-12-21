#include "game_window.h"

#include "frame_drawer.h"
#include "game_input.h"

#include "retricky/core/log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <thread>

namespace game_window {

namespace {

// The window starts at twice the game's picture size.
constexpr int kStartScale = 2;

// The longest the window thread waits for a frame before handling events and
// showing the last frame again.
constexpr std::chrono::milliseconds kLongestWait(50);

// Set from the command line before the window opens (see main.cpp).
bool borderlessFullScreen = false;

std::mutex mutex;
std::condition_variable frameReady;
Frame drawing;  // Being drawn by the game.
Frame finished; // Handed to the window thread.
bool hasFinishedFrame = false;
std::atomic<bool> drawerRunsVertexPrograms = false;
std::once_flag startOnce;
std::filesystem::path savedShaderFolder; // Guarded by mutex.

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

// Alt+Enter: a normal window becomes borderless full screen (at the
// desktop's own resolution, no mode change) and back.
void switchFullScreen(SDL_Window* window) {
    const bool isFullScreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
    SDL_SetWindowFullscreen(window, !isFullScreen);
    retricky::core::logInfo("window", isFullScreen ? "Alt+Enter: back to a window"
                                                   : "Alt+Enter: borderless full screen");
}

void windowFailedToOpen(const std::string& reason) {
    retricky::core::logError("window", "Could not open the window: " + reason);
}

// The window thread: opens the window, then shows each frame the game hands
// over and handles events until the window is closed.
void runWindow() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        windowFailedToOpen(SDL_GetError());
        return;
    }
    const SDL_WindowFlags fullScreen = borderlessFullScreen ? SDL_WINDOW_FULLSCREEN : 0;
    SDL_Window* window =
        SDL_CreateWindow("ReTricky", pictureWidth() * kStartScale, kGameHeight * kStartScale,
                         SDL_WINDOW_RESIZABLE | fullScreen);
    if (window == nullptr) {
        windowFailedToOpen(SDL_GetError());
        return;
    }
    // The GPU if possible; SDL's simple renderer (no depth buffer) if not.
    std::unique_ptr<FrameDrawer> drawer = createGpuDrawer(window);
    if (!drawer) {
        drawer = createSoftwareDrawer(window);
        if (drawer && pictureWidth() != kGameWidth) {
            // It draws the game's own 640 x 480 only.
            retricky::core::logInfo("window", "Wide screens need the GPU; drawing at 4:3");
            setAspectRatio(4.0f / 3.0f);
        }
    }
    if (!drawer) {
        windowFailedToOpen("no way to draw in it");
        return;
    }
    game_input::start();
    retricky::core::logInfo("window",
                            std::string("Window open, drawing with ") + drawer->description());
    int windowWidth = 0;
    int windowHeight = 0;
    SDL_SyncWindow(window); // Full screen may take a moment.
    SDL_GetWindowSizeInPixels(window, &windowWidth, &windowHeight);
    const bool isFullScreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
    retricky::core::logInfo(
        "window", std::string(isFullScreen ? "Borderless full screen, " : "In a window, ") +
                      std::to_string(windowWidth) + " x " + std::to_string(windowHeight) +
                      " pixels");
    if (drawer->runsVertexPrograms()) {
        if (SDL_getenv("RETRICKY_CPU_VERTEX_PROGRAMS") != nullptr) {
            retricky::core::logInfo("window", "Vertex programs run on the processor, as asked");
        } else {
            drawerRunsVertexPrograms = true;
            retricky::core::logInfo("window", "Vertex programs run on the GPU");
        }
    }

    Frame frame;
    std::uint64_t frameNumber = 0;
    for (;;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                quit();
            }
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_RETURN &&
                (event.key.mod & SDL_KMOD_ALT) != 0 && !event.key.repeat) {
                switchFullScreen(window);
                continue; // Not handed to the game as a press of Enter.
            }
            game_input::handleEvent(event);
        }
        game_input::update();
        {
            // Wait for the game's next frame, but not for long, so events are
            // still handled while the game is busy (loading, for example).
            std::unique_lock lock(mutex);
            frameReady.wait_for(lock, kLongestWait, [] { return hasFinishedFrame; });
            if (hasFinishedFrame) {
                frame = std::move(finished);
                finished = {};
                hasFinishedFrame = false;
            }
        }
        // The last frame is shown again when no new one came, so the window
        // keeps its picture (after a resize, for example).
        ++frameNumber;
        drawer->draw(frame, frameNumber, screenshotFileFor(frameNumber));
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
    for (int stage = 0; stage < kTextureStages; ++stage) {
        if (!(sampling[stage] == other.sampling[stage])) {
            return false;
        }
    }
    return samePixelShader && states == other.states && fog == other.fog &&
           visibilityTest == other.visibilityTest;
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

// The picture's width in game pixels, set once before the window opens.
std::atomic<int> pictureWidthInGamePixels = kGameWidth;

// Set from the command line before the game starts (see main.cpp).
float hudAspectRatio = 4.0f / 3.0f;
bool sunGlare = true;
float drawDistanceMultiple = 1.0f;
float fieldOfViewMultiple = 1.0f;
float hudSizeMultiple = 1.0f;
std::atomic<int> renderScalePercent = 100;
bool screenEdge = true; // Hidden.
bool menusCropped = true;
bool flatDrawsLogged = false;
std::atomic<TextureFiltering> chosenTextureFiltering = TextureFiltering::kAsTheGame;

// The game's gamma ramp, handed to each frame (guarded by mutex).
std::shared_ptr<const GammaRamp> currentGammaRamp;

void setAspectRatio(float widthOverHeight) {
    // An even number, so the margins on both sides are whole pixels.
    const int width = 2 * static_cast<int>(std::lround(kGameHeight * widthOverHeight / 2));
    pictureWidthInGamePixels = std::max(kGameWidth, width);
}

int pictureWidth() {
    return pictureWidthInGamePixels;
}

float sceneStretch() {
    return static_cast<float>(pictureWidth()) / kGameWidth;
}

void setHudAspectRatio(float widthOverHeight) {
    hudAspectRatio = widthOverHeight;
}

float hudMove() {
    const float move = (kGameHeight * hudAspectRatio - kGameWidth) / 2;
    return std::clamp(move, 0.0f, sideMargin());
}

void setScreenEdgeHidden(bool hidden) {
    screenEdge = hidden;
}

bool screenEdgeHidden() {
    return screenEdge;
}

void setMenusCroppedLikeTv(bool cropped) {
    menusCropped = cropped;
}

bool menusCroppedLikeTv() {
    return menusCropped;
}

void setSunGlare(bool shown) {
    sunGlare = shown;
}

bool sunGlareShown() {
    return sunGlare;
}

void setDrawDistance(float multiple) {
    drawDistanceMultiple = multiple;
}

float drawDistance() {
    return drawDistanceMultiple;
}

void setFieldOfView(float multiple) {
    fieldOfViewMultiple = multiple;
}

float fieldOfView() {
    return fieldOfViewMultiple;
}

void setHudSize(float multiple) {
    hudSizeMultiple = multiple;
}

float hudSize() {
    return hudSizeMultiple;
}

void setRenderScale(int percent) {
    renderScalePercent = percent;
}

int renderScale() {
    return renderScalePercent;
}

void setBorderlessFullScreen(bool fullScreen) {
    borderlessFullScreen = fullScreen;
}

void setTextureFiltering(TextureFiltering filtering) {
    chosenTextureFiltering = filtering;
}

TextureFiltering textureFiltering() {
    return chosenTextureFiltering;
}

void setGammaRamp(const GammaRamp& ramp) {
    std::lock_guard lock(mutex);
    if (!currentGammaRamp || *currentGammaRamp != ramp) {
        currentGammaRamp = std::make_shared<const GammaRamp>(ramp);
    }
}

void setLogFlatDraws(bool on) {
    flatDrawsLogged = on;
}

bool logFlatDraws() {
    return flatDrawsLogged;
}

float sideMargin() {
    return static_cast<float>(pictureWidth() - kGameWidth) / 2;
}

void setShaderCacheFolder(const std::filesystem::path& folder) {
    std::lock_guard lock(mutex);
    savedShaderFolder = folder;
}

std::filesystem::path shaderCacheFolder() {
    std::lock_guard lock(mutex);
    return savedShaderFolder;
}

bool gpuRunsVertexPrograms() {
    return drawerRunsVertexPrograms;
}

void drawProgram(const DrawSettings& settings, std::shared_ptr<const ProgramDraw> draw) {
    startWindowThread();
    std::lock_guard lock(mutex);
    Batch batch;
    batch.kind = Batch::Kind::kProgram;
    batch.settings = settings;
    batch.program = std::move(draw);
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

// The Xbox shows at most 60 frames a second (NTSC), and the game expects that
// pace even on faster screens. This waits until the next frame is due.
void waitForNextFrameTime() {
    using Clock = std::chrono::steady_clock;
    constexpr auto kFrameTime = std::chrono::nanoseconds(1'000'000'000LL * 1001 / 60000);
    static Clock::time_point due = Clock::now();
    const Clock::time_point now = Clock::now();
    if (now < due) {
        // SDL's precise delay, as a plain sleep on Windows can oversleep by
        // most of a frame.
        SDL_DelayPrecise(static_cast<Uint64>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(due - now).count()));
        due += kFrameTime;
    } else {
        // Behind (loading, for example): start counting again from now.
        due = now + kFrameTime;
    }
}

// Visibility test counts, by test number, until the game has read them.
// Only the latest few are kept: the game reads each soon after.
std::mutex visibilityMutex;
std::map<std::uint32_t, std::uint64_t> visibilityPixels;
constexpr std::size_t kMostVisibilityCounts = 64;

std::int64_t visibilityTestPixels(std::uint32_t number) {
    std::lock_guard lock(visibilityMutex);
    auto found = visibilityPixels.find(number);
    return found != visibilityPixels.end() ? static_cast<std::int64_t>(found->second) : -1;
}

void reportVisibilityTestPixels(std::uint32_t number, std::uint64_t pixels) {
    std::lock_guard lock(visibilityMutex);
    visibilityPixels[number] += pixels; // A test may have more than one draw.
    while (visibilityPixels.size() > kMostVisibilityCounts) {
        visibilityPixels.erase(visibilityPixels.begin());
    }
}

void present() {
    startWindowThread();
    waitForNextFrameTime();
    std::lock_guard lock(mutex);
    finished = std::move(drawing);
    finished.gammaRamp = currentGammaRamp;
    drawing = {};
    drawing.clearColour = finished.clearColour;
    hasFinishedFrame = true;
    frameReady.notify_one();
    // The game does not wait for the window: its pace comes from
    // waitForNextFrameTime. If the window is still busy showing an earlier
    // frame, this one replaces the frame waiting for it, so a slow window
    // shows fewer frames but the game itself keeps its speed.
}

} // namespace game_window
