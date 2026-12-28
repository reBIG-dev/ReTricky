#include "game_window.h"

#include "benchmark.h"
#include "frame_blender.h"
#include "frame_counter.h"
#include "frame_drawer.h"
#include "game_input.h"
#include "picture_pace.h"
#include "settings_menu.h"

#include "retricky/core/log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

namespace game_window {

namespace {

// The window starts at twice the game's picture size.
constexpr int kStartScale = 2;

// The longest the window thread waits for a frame before handling events and
// showing the last frame again.
constexpr std::chrono::milliseconds kLongestWait(50);

// The most frames the game draws a second: one after each step of its world.
constexpr int kGameFramesASecond = 60;

// Set from the command line before the window opens (see main.cpp).
bool borderlessFullScreen = false;
// True if the drawer can only draw the game's own 4:3.
std::atomic<bool> onlyTheGamesShape = false;
std::atomic<int> frameLimit = kGameFramesASecond;

std::mutex mutex;
std::condition_variable frameReady;
Frame drawing;  // Being drawn by the game.
Frame finished; // Handed to the window thread.
Frame spare;    // An emptied one, whose memory the next frame uses.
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

// See runBenchmark; set before the window opens.
struct BenchmarkWanted {
    retricky::settings::GameSettings playersSettings;
    std::filesystem::path reportFile;
};
std::optional<BenchmarkWanted> benchmarkWanted;

// The settings file, the screenshot folder and the files from the disc; set
// before the window opens.
std::filesystem::path menuSettingsFile;
std::filesystem::path menuGameData;
std::filesystem::path screenshots;

// The file for a screenshot taken now, such as
// "2026-12-23_15-42-10-250_snow-look-ps2.png"; "" if its folder cannot be made.
std::string newScreenshotFile(const std::string& chosenSetting) {
    std::error_code error;
    std::filesystem::create_directories(screenshots, error);

    SDL_Time now = 0;
    SDL_DateTime date{};
    if (error || !SDL_GetCurrentTime(&now) || !SDL_TimeToDateTime(now, &date, true)) {
        return "";
    }

    char name[64];
    std::snprintf(name, sizeof(name), "%04d-%02d-%02d_%02d-%02d-%02d-%03d", date.year, date.month,
                  date.day, date.hour, date.minute, date.second, date.nanosecond / 1'000'000);
    std::string fileName = name;
    if (!chosenSetting.empty()) {
        fileName += "_" + chosenSetting;
    }

    const std::u8string path = (screenshots / (fileName + ".png")).u8string();
    return {path.begin(), path.end()}; // SDL wants UTF-8.
}

// For testing: with the environment variable RETRICKY_SCREENSHOT_FRAME set to
// a frame number, that frame is saved as screenshot.png in the current folder.
std::string screenshotFileFor(std::uint64_t frameNumber) {
    static const char* wanted = SDL_getenv("RETRICKY_SCREENSHOT_FRAME");
    if (wanted == nullptr || std::strtoull(wanted, nullptr, 10) != frameNumber) {
        return "";
    }
    retricky::core::logInfo("window",
                            "Saving frame " + std::to_string(frameNumber) + " as screenshot.png");
    return "screenshot.png";
}

// F10 switches soft shadows on and off, so their effect can be compared
// without opening the menu. Returns whether the key was that one.
bool switchLookWithKey(SDL_Keycode key, SettingsMenu& menu) {
    if (key == SDLK_F10) {
        menu.flip(&retricky::settings::GameSettings::softShadows);
        return true;
    }
    return false;
}

// Alt+Enter: a normal window becomes borderless full screen (at the
// desktop's own resolution, no mode change) and back.
void switchFullScreen(SDL_Window* window) {
    const bool isFullScreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
    SDL_SetWindowFullscreen(window, !isFullScreen);
    retricky::core::logInfo("window", isFullScreen ? "Alt+Enter: back to a window"
                                                   : "Alt+Enter: borderless full screen");
}

// Makes the window full screen, or not, when that is chosen in the menu.
void followWindowMode(SDL_Window* window) {
    static bool followed = borderlessFullScreen;
    if (followed != borderlessFullScreen) {
        followed = borderlessFullScreen;
        SDL_SetWindowFullscreen(window, followed);
    }
}

void windowFailedToOpen(const std::string& reason) {
    retricky::core::logError("window", "Could not open the window: " + reason);
}

// Waits for the game's next frame, but not for long, so the caller can do
// other things while the game is busy (loading, for example). The new frame
// takes the place of the given one, which is done with. Returns false if none
// came.
bool takeFinishedFrame(Frame& frame) {
    Frame doneWith;
    {
        std::unique_lock lock(mutex);
        if (!frameReady.wait_for(lock, kLongestWait, [] { return hasFinishedFrame; })) {
            return false;
        }

        doneWith = std::exchange(frame, std::move(finished));
        hasFinishedFrame = false;
    }

    // Emptied outside the lock, so the game does not wait for it.
    doneWith.empty();
    std::lock_guard lock(mutex);
    spare = std::move(doneWith);
    return true;
}

// Works out the pictures in between the game's frames on a thread of its own.
// In a busy race that takes several milliseconds, which would hold up the
// window's pictures.
class BlendingThread {
  public:
    using Clock = std::chrono::steady_clock;

    // One frame of the game, with the way to it from the frame before.
    struct Way {
        FrameBlender blender;
        PicturePace pace;
        Clock::duration work{}; // The time from getting the frame to this.
    };

    // Runs until the program ends.
    void start() {
        std::thread([this] { run(); }).detach();
    }

    // Waits a while for the next way, if it is not ready yet.
    void waitForNext() {
        std::unique_lock lock(mutex_);
        wayReady_.wait_for(lock, kLongestWait, [this] { return hasNext_; });
    }

    // Swaps the way shown for the next one, if that starts by the given time.
    bool takeNext(std::unique_ptr<Way>& shown, PicturePace::Time pictureTime) {
        std::lock_guard lock(mutex_);
        if (!hasNext_ || pictureTime < next_->pace.wayStart()) {
            return false;
        }
        std::swap(shown, next_);
        hasNext_ = false;
        return true;
    }

  private:
    void run() {
        Frame before;
        Frame after;
        std::vector<FrameBlender::Step> steps; // Of the draws in the last frame.
        auto way = std::make_unique<Way>();
        PicturePace pace;

        for (;;) {
            if (!takeFinishedFrame(before)) {
                continue;
            }

            std::swap(before, after); // What was after is before the new one.
            way->blender.start(before, after, steps);
            const Clock::time_point ready = Clock::now();
            pace.frameArrived(after.handedOver, ready);
            way->pace = pace;
            way->work = ready - after.handedOver;
            std::lock_guard lock(mutex_);
            std::swap(way, next_);
            hasNext_ = true;
            wayReady_.notify_one();
        }
    }

    std::mutex mutex_;
    std::condition_variable wayReady_;
    std::unique_ptr<Way> next_ = std::make_unique<Way>(); // Guarded by mutex_.
    bool hasNext_ = false;                                // The same.
};

// Shows the game's frames, one picture after another. With a limit of more
// than the game draws, there are pictures in between two frames as well.
class FrameShower {
  public:
    FrameShower(SDL_Window* window, FrameDrawer& drawer) : window_(window), drawer_(drawer) {}

    // savedAs: the file to save the picture in as well; "" for none.
    void showNextPicture(const std::string& savedAs) {
        ++pictureNumber_;
        const std::string file = savedAs.empty() ? screenshotFileFor(pictureNumber_) : savedAs;
        const char* screenshotFile = file.empty() ? nullptr : file.c_str();

        // Once started, the blending thread takes the game's frames until the
        // program ends, also if a lower limit is chosen in the menu.
        if (!inBetween_ && showsPicturesInBetween() && drawer_.runsVertexPrograms()) {
            inBetween_ = true;
            blendingThread_.start();
        }

        if (inBetween_) {
            showPictureInBetween(screenshotFile);
            return;
        }

        // The last frame is shown again when no new one came, so the window
        // keeps its picture (after a resize, for example).
        if (takeFinishedFrame(frame_)) {
            frameCounter_.pictureShown();
        }

        ++frameNumber_;
        drawer_.draw(frame_, frameNumber_, screenshotFile);
    }

    // How many pictures a second there were lately, without those shown twice.
    int picturesASecond() {
        return frameCounter_.perSecond(Clock::now());
    }

  private:
    using Clock = std::chrono::steady_clock;
    using Seconds = PicturePace::Seconds;
    using Time = PicturePace::Time;

    void showPictureInBetween(const char* screenshotFile) {
        // Once the picture has come all the way to the game's last frame, it
        // stays the same until there is a new one.
        if (!moving_) {
            blendingThread_.waitForNext();
        }

        const Time pictureTime = waitForPictureTime();
        const bool newFrame = blendingThread_.takeNext(way_, pictureTime);
        if (newFrame) {
            ++frameNumber_;
            moving_ = way_->blender.movesAnything();
            countForLog();
        }

        if (newFrame || moving_) {
            frameCounter_.pictureShown();
        }

        const float progress = way_->pace.progressAt(pictureTime);
        if (moving_) {
            way_->blender.moveTo(progress);
            moving_ = progress < 1.0f;
        }

        if (newFrame) {
            drawer_.draw(way_->blender.picture(), frameNumber_, screenshotFile);
        } else {
            drawer_.drawMoved(way_->blender.picture(), frameNumber_, screenshotFile);
        }
    }

    void countForLog() {
        const FrameBlender::Statistics& last = way_->blender.statistics();
        totalWork_ += way_->work;
        draws_ += last.draws;
        drawsFound_ += last.found;
        newViews_ += last.cut ? 1 : 0;
        ++frames_;
        logIfDue();
    }

    // The screen's refreshes a second, or 0 if not known.
    float refreshRate() const {
        const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_));
        return mode != nullptr ? mode->refresh_rate : 0.0f;
    }

    // Waits until the next picture is due, and returns the time it is for.
    Time waitForPictureTime() {
        const float refreshes = verticalSyncOn() ? refreshRate() : 0.0f;
        const auto limit = static_cast<float>(frameLimit);

        // With vertical sync, drawing already waits for the screen, so a limit
        // about as high as its refresh rate is left out: the two would never
        // agree exactly, and now and then a picture would be missed.
        const bool screenKeepsPace =
            refreshes > 0 && (frameLimit == kNoFrameRateLimit || limit > refreshes - 1);

        const float picturesASecond = screenKeepsPace ? refreshes : limit;
        Time now = Clock::now();
        if (picturesASecond <= 0) {
            return now;
        }

        const Seconds step(1.0 / static_cast<double>(picturesASecond));
        Time due = lastPictureTime_ + step;

        // The screen decides when the picture is seen, so here it is enough
        // not to run far ahead of it.
        const Time earliest = screenKeepsPace ? due - step / 2 : due;
        if (now < earliest) {
            SDL_DelayPrecise(static_cast<Uint64>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(earliest - now).count()));
            now = earliest;
        }

        const Seconds late = now - due;
        if (late > (screenKeepsPace ? step * 1.5 : step / 4)) {
            due = now; // A picture was missed: go on from here.
        } else if (screenKeepsPace) {
            // Even steps, as the screen shows them, slowly drawn to the clock.
            due += late * 0.1;
        }

        lastPictureTime_ = due;
        return due;
    }

    // Says every 10 seconds how well the pictures in between go.
    void logIfDue() {
        const Clock::time_point now = Clock::now();
        if (now - lastLogged_ < std::chrono::seconds(10)) {
            return;
        }

        char text[200];
        std::snprintf(text, sizeof(text),
                      "Pictures in between: %.0f of %.0f draws found in the frame before, worked "
                      "out in %.1f ms a frame; %d of %d frames began a new view",
                      static_cast<double>(drawsFound_) / frames_,
                      static_cast<double>(draws_) / frames_, totalWork_.count() * 1000 / frames_,
                      newViews_, frames_);
        retricky::core::logInfo("window", text);
        lastLogged_ = now;
        totalWork_ = {};
        draws_ = 0;
        drawsFound_ = 0;
        newViews_ = 0;
        frames_ = 0;
    }

    SDL_Window* window_;
    FrameDrawer& drawer_;
    bool inBetween_ = false; // Pictures in between are shown.

    std::uint64_t pictureNumber_ = 0;
    std::uint64_t frameNumber_ = 0;
    Frame frame_; // Without pictures in between: the game's last.

    // With pictures in between:
    BlendingThread blendingThread_;
    std::unique_ptr<BlendingThread::Way> way_ = std::make_unique<BlendingThread::Way>();
    bool moving_ = false; // Not yet all the way to the game's last frame.
    Time lastPictureTime_{};

    // Since the last line in the log.
    Clock::time_point lastLogged_ = Clock::now();
    Seconds totalWork_{};
    std::uint64_t draws_ = 0;
    std::uint64_t drawsFound_ = 0;
    int newViews_ = 0;
    int frames_ = 0;
    FrameCounter frameCounter_;
};

// How the window is opened. Macs with a Retina screen only give it all of the screen's
// pixels when asked; elsewhere it has them already.
#ifdef __APPLE__
constexpr SDL_WindowFlags kWindowFlags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#else
constexpr SDL_WindowFlags kWindowFlags = SDL_WINDOW_RESIZABLE;
#endif

// The window thread: opens the window, then shows each frame the game hands
// over and handles events until the window is closed.
// With a benchmark, no key or button of the player's reaches the game or the
// menu; Escape stops it early.
void runWindow() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        windowFailedToOpen(SDL_GetError());
        return;
    }

    const SDL_WindowFlags fullScreen = borderlessFullScreen ? SDL_WINDOW_FULLSCREEN : 0;
    SDL_Window* window = SDL_CreateWindow("ReTricky", pictureWidth() * kStartScale,
                                          kGameHeight * kStartScale, kWindowFlags | fullScreen);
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

        onlyTheGamesShape = true;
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

    FrameShower shower(window, *drawer);
    SettingsMenu menu(menuSettingsFile, menuGameData);
    std::unique_ptr<Benchmark> benchmark;
    if (benchmarkWanted) {
        benchmark = std::make_unique<Benchmark>(benchmarkWanted->playersSettings,
                                                benchmarkWanted->reportFile, *drawer);
    }

    for (;;) {
        std::string screenshotFile;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                quit();
            }

            if (benchmark) {
                if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) {
                    benchmark->stop();
                }

                continue;
            }

            if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_RETURN &&
                (event.key.mod & SDL_KMOD_ALT) != 0 && !event.key.repeat) {
                switchFullScreen(window);
                continue; // Not handed to the game as a press of Enter.
            }

            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
                switchLookWithKey(event.key.key, menu)) {
                continue;
            }

            if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_F2) {
                if (!event.key.repeat) {
                    screenshotFile = newScreenshotFile(menu.chosenSettingForFileName());
                    menu.setMessage(screenshotFile.empty() ? "Could not make the screenshots folder"
                                                           : "Saved in user-data, screenshots");
                }

                continue;
            }

            if (menu.handleEvent(event, window)) {
                continue;
            }

            game_input::handleEvent(event);
        }

        if (benchmark && !benchmark->prepareNextPicture()) {
            quit();
        }

        game_input::setGameListens(!menu.isOpen());
        game_input::update();
        followWindowMode(window);
        int height = 0;
        SDL_GetWindowSizeInPixels(window, nullptr, &height);
        menu.setFrameRate(shower.picturesASecond());
        const SDL_Surface* menuPicture = benchmark ? nullptr : menu.picture(height);
        drawer->showMenu(menuPicture, menu.pictureNumber());
        shower.showNextPicture(screenshotFile);

        if (benchmark) {
            benchmark->pictureShown();
        }
    }
}

#ifdef __APPLE__
// macOS only lets a program's first thread open windows. That thread waits here in
// playGame() until the game asks for the window.
std::mutex stageMutex;
std::condition_variable stageChanged;
bool windowWanted = false; // These two are guarded by stageMutex.
bool gameEnded = false;

void startWindowThread() {
    std::call_once(startOnce, [] {
        {
            std::lock_guard lock(stageMutex);
            windowWanted = true;
        }
        stageChanged.notify_all();
    });
}

// Ends a game that ran beside the window. Without a window, playGame() returns instead.
void endGame(const std::exception_ptr& problem) {
    std::lock_guard lock(stageMutex);
    gameEnded = true;
    stageChanged.notify_all();
    if (!windowWanted) {
        return;
    }

    try {
        if (problem) {
            std::rethrow_exception(problem);
        }
    } catch (const std::exception& error) {
        retricky::core::logError("main", error.what());
        std::_Exit(1);
    }
    std::_Exit(0); // At once, as in quit().
}
#else
void startWindowThread() {
    std::call_once(startOnce, [] { std::thread(runWindow).detach(); });
}
#endif

} // namespace

void playGame(const std::function<void()>& game) {
#ifdef __APPLE__
    SDL_Init(SDL_INIT_EVENTS); // SDL takes the thread that calls it first for the main one.
    std::exception_ptr problem;
    std::thread gameThread([&game, &problem] {
        try {
            game();
        } catch (...) {
            problem = std::current_exception();
        }
        endGame(problem);
    });

    bool openWindow = false;
    {
        std::unique_lock lock(stageMutex);
        stageChanged.wait(lock, [] { return windowWanted || gameEnded; });
        openWindow = windowWanted;
    }
    if (openWindow) {
        runWindow(); // Only returns if no window could be opened.
    }

    gameThread.join();
    if (problem) {
        std::rethrow_exception(problem);
    }
#else
    game();
#endif
}

void clear(std::uint32_t argbColour) {
    startWindowThread();
    std::lock_guard lock(mutex);
    drawing.empty();
    drawing.clearColour = argbColour;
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
        if (textures[stage] != other.textures[stage] ||
            previousPicture[stage] != other.previousPicture[stage]) {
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

// The picture's width in game pixels.
std::atomic<int> pictureWidthInGamePixels = kGameWidth;

// Set before the game starts (see main.cpp) and by the settings menu.
std::atomic<float> hudAspectRatio = 4.0f / 3.0f;
std::atomic<bool> titleFiller = true;
std::atomic<bool> cinematicBars = true;
std::atomic<float> drawDistanceMultiple = 1.0f;
std::atomic<float> fieldOfViewMultiple = 1.0f;
std::atomic<bool> firstPersonView = false;
std::atomic<bool> shadowsSoftened = false;
std::atomic<bool> edgesSmoothed = true;
std::atomic<bool> snowSmoothed = false;
std::atomic<bool> hdTexturesOn = false;
std::atomic<bool> hdTexturesSupported = false;
std::atomic<int> shadowSoftnessPercent = 50;
std::atomic<float> hudSizeMultiple = 1.0f;
std::atomic<int> renderScalePercent = 100;
std::atomic<bool> verticalSync = true;
std::atomic<bool> steadyFrameRate = false;
std::atomic<bool> screenEdge = true; // Hidden.
std::atomic<bool> menusCropped = true;
bool flatDrawsLogged = false;
bool sceneDrawsLogged = false;
std::atomic<TextureFiltering> chosenTextureFiltering = TextureFiltering::kAsTheGame;

// The game's gamma ramp, handed to each frame (guarded by mutex).
std::shared_ptr<const GammaRamp> currentGammaRamp;

void setAspectRatio(float widthOverHeight) {
    if (onlyTheGamesShape) {
        return;
    }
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

void setTitleFiller(bool shown) {
    titleFiller = shown;
}

bool titleFillerShown() {
    return titleFiller;
}

void setCinematicBars(bool shown) {
    cinematicBars = shown;
}

bool cinematicBarsShown() {
    return cinematicBars;
}

void setDrawDistance(float multiple) {
    drawDistanceMultiple = multiple;
}

float drawDistance() {
    return drawDistanceMultiple;
}

void setFirstPerson(bool firstPerson) {
    firstPersonView = firstPerson;
}

bool firstPerson() {
    return firstPersonView;
}

void setSmoothEdges(bool smooth) {
    edgesSmoothed = smooth;
}

bool smoothEdges() {
    return edgesSmoothed;
}

void setSmoothSnow(bool smooth) {
    snowSmoothed = smooth;
}

bool smoothSnow() {
    return snowSmoothed;
}

void setHdTextures(bool on) {
    hdTexturesOn = on;
}

bool hdTextures() {
    return hdTexturesOn && hdTexturesSupported;
}

void setHdTexturesSupported(bool supported) {
    hdTexturesSupported = supported;
}

void setSoftShadows(bool soft, int softness) {
    shadowsSoftened = soft;
    shadowSoftnessPercent = std::clamp(softness, 0, 100);
}

bool softShadows() {
    return shadowsSoftened;
}

int shadowSoftness() {
    return shadowSoftnessPercent;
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

void setFrameRateLimit(int framesASecond) {
    frameLimit = framesASecond;
}

int frameRateLimit() {
    return frameLimit;
}

void setSteadyFrameRate(bool steady) {
    steadyFrameRate = steady;
}

bool steadyFrameRateOn() {
    return steadyFrameRate;
}

bool showsPicturesInBetween() {
    return frameLimit == kNoFrameRateLimit || frameLimit > kGameFramesASecond;
}

void setVerticalSync(bool on) {
    verticalSync = on;
}

bool verticalSyncOn() {
    return verticalSync;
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

void setLogSceneDraws(bool on) {
    sceneDrawsLogged = on;
}

bool logSceneDraws() {
    return sceneDrawsLogged;
}

float sideMargin() {
    return static_cast<float>(pictureWidth() - kGameWidth) / 2;
}

void runBenchmark(const retricky::settings::GameSettings& playersSettings,
                  const std::filesystem::path& reportFile) {
    benchmarkWanted = {playersSettings, reportFile};
}

void setSettingsMenuFiles(const std::filesystem::path& settingsFile,
                          const std::filesystem::path& screenshotFolder,
                          const std::filesystem::path& gameData) {
    menuSettingsFile = settingsFile;
    menuGameData = gameData;
    screenshots = screenshotFolder;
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

ProgramDrawData& programDrawData() {
    return drawing.programDrawData;
}

std::vector<ProgramDraw>& programDraws() {
    return drawing.programDraws;
}

void drawProgram(const DrawSettings& settings, const ProgramDraw& draw) {
    startWindowThread();
    std::lock_guard lock(mutex);
    Batch& batch = drawing.batches.emplace_back();
    batch.kind = Batch::Kind::kProgram;
    batch.settings = settings;
    batch.programDraw = static_cast<std::uint32_t>(drawing.programDraws.size());
    drawing.programDraws.push_back(draw);
}

void drawFullScreen(std::shared_ptr<const TextureImage> picture) {
    startWindowThread();
    std::lock_guard lock(mutex);
    Batch batch;
    batch.kind = Batch::Kind::kFullScreen;
    batch.settings.textures[0] = std::move(picture);
    drawing.batches.push_back(std::move(batch));
}

// The game moves its world 60 times a second, by a timer, and draws after
// that, so there are never more than 60 different pictures a second. This
// waits until the next frame is due. The pace must be exactly the timer's: a
// little slower (such as a TV's 59.94), and every so often the world moves
// twice between two frames, which shows as a small jerk.
void waitForNextFrameTime() {
    using Clock = std::chrono::steady_clock;
    const int limit = frameLimit; // The menu can change it at any time.
    const int framesASecond =
        limit == kNoFrameRateLimit ? kGameFramesASecond : std::min(limit, kGameFramesASecond);

    const auto frameTime = std::chrono::nanoseconds(1'000'000'000LL / framesASecond);
    static Clock::time_point due = Clock::now();
    const Clock::time_point now = Clock::now();
    if (now < due) {
        // SDL's precise delay, as a plain sleep on Windows can oversleep by
        // most of a frame.
        SDL_DelayPrecise(static_cast<Uint64>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(due - now).count()));
        due += frameTime;
    } else {
        // Behind (loading, for example): start counting again from now.
        due = now + frameTime;
    }
}

// Visibility test counts, by test number, until the game has read them.
// Only the latest few are kept: the game reads each soon after.
std::mutex visibilityMutex;
std::map<std::uint32_t, std::uint64_t> visibilityPixels;
constexpr std::size_t kMostVisibilityCounts = 1024;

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
    if (hasFinishedFrame) {
        // The window never got to the last one: its memory is used again.
        std::swap(finished, drawing);
        drawing.empty();
    } else {
        finished = std::move(drawing);
        drawing = std::exchange(spare, {});
    }

    finished.gammaRamp = currentGammaRamp;
    finished.handedOver = std::chrono::steady_clock::now();
    drawing.clearColour = finished.clearColour;
    hasFinishedFrame = true;
    frameReady.notify_one();

    // The game does not wait for the window: its pace comes from
    // waitForNextFrameTime. If the window is still busy showing an earlier
    // frame, this one replaces the frame waiting for it, so a slow window
    // shows fewer frames but the game itself keeps its speed.
}

} // namespace game_window
