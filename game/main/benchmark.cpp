#include "benchmark.h"

#include "game_cheats.h"
#include "game_input.h"
#include "game_window.h"
#include "live_settings.h"

#include "retricky/core/build_info.h"
#include "retricky/core/log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <numeric>
#include <utility>

namespace game_window {

namespace {

using std::chrono::milliseconds;
using std::chrono::seconds;

// Each press lasts this long, so the game cannot miss it.
constexpr milliseconds kPressLength(150);
// While going through the menus, and while the course loads and shows itself.
constexpr milliseconds kMenuPresses(1500);
constexpr milliseconds kLoadingPresses(3000);
// From the course being loaded to the race being well under way.
constexpr seconds kUntilRacing(50);
// If there is no race by now, the menus are not as expected.
constexpr seconds kLongestWay(300);
// What a change of settings stirs up is left out of a test.
constexpr milliseconds kSettling(1200);

double millisecondsBetween(std::chrono::steady_clock::time_point start,
                           std::chrono::steady_clock::time_point end) {
    return std::chrono::duration<double, std::milli>(end - start).count();
}

std::string padded(std::string text, std::size_t width) {
    text.resize(std::max(width, text.size()), ' ');
    return text;
}

} // namespace

Benchmark::Benchmark(const Settings& playersSettings, std::filesystem::path reportFile,
                     const FrameDrawer& drawer)
    : players_(playersSettings), inUse_(playersSettings), reportFile_(std::move(reportFile)),
      drawer_(drawer) {
    describeTests();
    report_.push_back("ReTricky benchmark, " + std::string(retricky::core::versionString()));
    report_.push_back("Drawing with " + std::string(drawer.description()));
    report_.push_back("Processor: " + std::to_string(SDL_GetNumLogicalCPUCores()) +
                      " threads; memory: " + std::to_string(SDL_GetSystemRAM()) + " MB");
    if (const SDL_DisplayMode* screen = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay())) {
        report_.push_back("Screen: " + std::to_string(screen->w) + " x " +
                          std::to_string(screen->h) + " at " +
                          std::to_string(static_cast<int>(screen->refresh_rate + 0.5f)) + " Hz");
    }

    report_.push_back("");
    report_.push_back("Times are in milliseconds. \"Slowest 1%\" is the frame rate during the "
                      "slowest one in a hundred pictures.");
    report_.push_back("");
    report_.push_back(padded("Test", 44) + "Picture      Frames/s  Slowest 1%  Longest  Card "
                                           "works  Drawing  Waiting");
    retricky::core::logInfo("benchmark", "Started: " + std::to_string(tests_.size()) + " tests");
}

Benchmark::~Benchmark() {
    SDL_DestroyProcess(cardQuestion_);
}

void Benchmark::addTest(std::string name, const std::function<void(Settings&)>& change) {
    // Everything as cheap to draw as it gets, and nothing holding the frame
    // rate back, so each test shows what its own change costs.
    Settings settings;
    settings.windowMode = "borderless";
    settings.aspect = players_.aspect;
    settings.hudAspect = players_.hudAspect;
    settings.frameRate = retricky::settings::kUnlimitedFrameRate;
    settings.steadyFrameRate = false;
    settings.verticalSync = false;
    change(settings);
    tests_.push_back({std::move(name), settings});
}

void Benchmark::describeTests() {
    const auto scales = {75, 100, 125, 150, 175, 200};
    addTest("Warming up", [](Settings&) {});
    for (const int scale : scales) {
        addTest("Render scale " + std::to_string(scale) + "%",
                [scale](Settings& settings) { settings.renderScale = scale; });
    }
    tests_.back().length = seconds(10); // Time for the large picture check.
    tests_.back().name += " (longer)";

    tests_.push_back(tests_.front());
    tests_.back().name = "Smooth edges off";
    tests_.back().smoothEdges = false;
    addTest("Soft shadows", [](Settings& settings) { settings.softShadows = true; });
    addTest("Sharper textures", [](Settings& settings) { settings.sharperTextures = true; });
    addTest("HD HUD and menus off", [](Settings& settings) { settings.hdHud = false; });
    addTest("HD textures off", [](Settings& settings) { settings.hdTextures = false; });
    addTest("Draw distance far", [](Settings& settings) { settings.drawDistance = "far"; });
    addTest("Draw distance max", [](Settings& settings) { settings.drawDistance = "max"; });
    addTest("PS2 snow", [](Settings& settings) { settings.snowLook = "ps2"; });
    addTest("Snowing", [](Settings& settings) { settings.snowfall = "always"; });
    addTest("Sun glare off", [](Settings& settings) { settings.sunGlare = "off"; });

    for (const int view : {75, 125, 150}) {
        addTest("Field of view " + std::to_string(view) + "%",
                [view](Settings& settings) { settings.fieldOfView = view; });
    }

    for (const int size : {50, 150}) {
        addTest("Race HUD size " + std::to_string(size) + "%",
                [size](Settings& settings) { settings.hudSize = size; });
    }

    for (const char* shape : {"4:3", "16:9", "21:9", "32:9"}) {
        addTest(std::string("Screen shape ") + shape,
                [shape](Settings& settings) { settings.aspect = shape; });
    }

    for (const bool sync : {false, true}) {
        for (const int limit : {30, 60, 120, 144, 240, 0}) {
            addTest((limit == 0 ? std::string("No limit") : "Limit " + std::to_string(limit)) +
                        (sync ? ", vsync on" : ", vsync off"),
                    [sync, limit](Settings& settings) {
                        settings.verticalSync = sync;
                        settings.frameRate = limit;
                    });
        }
    }

    auto everything = [](Settings& settings) {
        settings.softShadows = true;
        settings.sharperTextures = true;
        settings.drawDistance = "max";
    };

    for (const int scale : scales) {
        addTest("Everything on, " + std::to_string(scale) + "%",
                [&everything, scale](Settings& settings) {
                    everything(settings);
                    settings.renderScale = scale;
                });
    }

    addTest("Everything on, 200%, steady frame rate", [&everything](Settings& settings) {
        everything(settings);
        settings.renderScale = 200;
        settings.steadyFrameRate = true;
    });

    tests_.back().length = seconds(8);

    // The player's own settings last, paused and then with the race going on.
    addTest("Your settings", [this](Settings& settings) {
        settings = players_;
        settings.windowMode = "borderless";
    });
    addTest("Racing, your settings, steady rate off", [this](Settings& settings) {
        settings = players_;
        settings.windowMode = "borderless";
        settings.steadyFrameRate = false;
    });
    tests_.back().length = seconds(10);
    tests_.back().racing = true;
    addTest("Racing, 100%, no limit, vsync off", [](Settings&) {});
    tests_.back().length = seconds(10);
    tests_.back().racing = true;
}

bool Benchmark::prepareNextPicture() {
    letGoWhenDue();
    const Clock::duration inStage = Clock::now() - stageStarted_;
    switch (stage_) {
    case Stage::kGettingIntoRace:
        if (game_cheats::courseLoaded()) {
            enter(Stage::kStartingRace);
        } else if (inStage > kLongestWay) {
            report_.push_back("(No race was reached: these are for the menus.)");
            enter(Stage::kMeasuring);
            startTest();
        } else {
            pressEvery(kMenuPresses);
        }
        break;
    case Stage::kStartingRace:
        if (inStage > kUntilRacing) {
            press(game_input::kStart, false);
            paused_ = true;
            enter(Stage::kMeasuring);
            startTest();
        } else if (inStage < kUntilRacing - kLoadingPresses) {
            pressStartNext_ = false; // Only A: Start would pause the race.
            pressEvery(kLoadingPresses);
        }
        break;
    case Stage::kMeasuring:
        if (Clock::now() - testStarted_ > tests_[test_].length) {
            finishTest();
            saveReport(); // After every test, in case the game is closed early.
            if (++test_ == tests_.size()) {
                finish();
            } else {
                startTest();
            }
        }
        break;
    case Stage::kFinished:
        return false;
    }

    return true;
}

void Benchmark::stop() {
    report_.push_back("(Stopped here with Escape.)");
    finish();
}

void Benchmark::enter(Stage stage) {
    stage_ = stage;
    stageStarted_ = Clock::now();
}

// Presses Start and A in turn: one of them is what each menu waits for.
void Benchmark::pressEvery(milliseconds time) {
    if (Clock::now() - lastPress_ < time) {
        return;
    }
    press(pressStartNext_ ? game_input::kStart : std::uint16_t{0}, !pressStartNext_);
    pressStartNext_ = !pressStartNext_;
}

void Benchmark::press(std::uint16_t button, bool a) {
    game_input::Pad pad;
    pad.pluggedIn = true;
    pad.buttons = button;
    pad.analogButtons[game_input::kA] = a ? 255 : 0;
    game_input::playWith(pad);
    pressing_ = true;
    lastPress_ = Clock::now();
}

void Benchmark::letGoWhenDue() {
    if (pressing_ && Clock::now() - lastPress_ < kPressLength) {
        return;
    }
    game_input::Pad pad;
    pad.pluggedIn = true;
    game_input::playWith(pad); // Nothing pressed, whatever the player does.
    pressing_ = false;
}

void Benchmark::startTest() {
    const Test& test = tests_[test_];
    retricky::core::logInfo("benchmark", "Test " + std::to_string(test_ + 1) + " of " +
                                             std::to_string(tests_.size()) + ": " + test.name);
    applyChanges(inUse_, test.settings);
    inUse_ = test.settings;
    setSmoothEdges(test.smoothEdges);

    if (test.racing && paused_) {
        press(game_input::kStart, false);
        paused_ = false;
    }

    testStarted_ = Clock::now();
    lastPicture_ = {};
    pictureTimes_.clear();
    cardWorking_ = 0;
    waiting_ = 0;
    drawing_ = 0;
}

void Benchmark::pictureShown() {
    const Clock::time_point now = Clock::now();
    if (stage_ != Stage::kMeasuring || now - testStarted_ < kSettling) {
        return;
    }

    const PictureTimes times = drawer_.lastPictureTimes();
    lastTimes_ = times;
    if (lastPicture_ == Clock::time_point{}) {
        lastPicture_ = now;
        askCard();
        return;
    }

    pictureTimes_.push_back(millisecondsBetween(lastPicture_, now));
    lastPicture_ = now;
    cardWorking_ += times.cardWorking;
    waiting_ += times.waiting;
    drawing_ += times.drawing;
}

void Benchmark::finishTest() {
    const std::string name = padded(tests_[test_].name, 44);
    if (pictureTimes_.empty()) {
        report_.push_back(name + "too slow to measure");
        return;
    }

    const auto pictures = static_cast<double>(pictureTimes_.size());
    const double all = std::accumulate(pictureTimes_.begin(), pictureTimes_.end(), 0.0);
    std::sort(pictureTimes_.begin(), pictureTimes_.end(), std::greater<>());
    const std::size_t slowest = std::max<std::size_t>(1, pictureTimes_.size() / 100);
    const double slowestTime =
        std::accumulate(pictureTimes_.begin(),
                        pictureTimes_.begin() + static_cast<std::ptrdiff_t>(slowest), 0.0) /
        static_cast<double>(slowest);
    char line[200];
    std::snprintf(line, sizeof(line), "%5d x %-5d %8.1f %11.1f %8.1f %11.2f %8.2f %8.2f",
                  lastTimes_.width, lastTimes_.height, 1000 * pictures / all, 1000 / slowestTime,
                  pictureTimes_.front(), cardWorking_ / pictures, drawing_ / pictures,
                  waiting_ / pictures);
    report_.push_back(name + line);

    const std::string memory = drawer_.memoryInUse();
    if (!memory.empty()) {
        report_.push_back("    " + memory);
    }

    const std::string card = cardsAnswer();
    if (!card.empty()) {
        report_.push_back("    " + card);
    }

    retricky::core::logInfo("benchmark", name + line);
}

// Asks NVIDIA's own tool, which comes with its driver, what the card is doing.
// Without it, the report has no such lines.
void Benchmark::askCard() {
    const char* const question[] = {
        "nvidia-smi",
        "--query-gpu=utilization.gpu,clocks.gr,clocks.mem,memory.used,power.draw,pstate,"
        "pcie.link.gen.current,pcie.link.width.current,temperature.gpu",
        "--format=csv,noheader", nullptr};
    SDL_DestroyProcess(cardQuestion_);
    cardQuestion_ = SDL_CreateProcess(question, true);
}

std::string Benchmark::cardsAnswer() {
    if (cardQuestion_ == nullptr) {
        return "";
    }

    int exitCode = 0;
    std::string answer;
    if (SDL_WaitProcess(cardQuestion_, false, &exitCode) && exitCode == 0) {
        std::size_t size = 0;
        if (void* text = SDL_ReadProcess(cardQuestion_, &size, &exitCode)) {
            answer.assign(static_cast<const char*>(text), size);
            SDL_free(text);
        }

        while (!answer.empty() && (answer.back() == '\n' || answer.back() == '\r')) {
            answer.pop_back();
        }

        answer = "nvidia-smi (use, clock, memory clock, memory, power, state, PCIe version and "
                 "lanes, temperature): " +
                 answer;
    }

    SDL_DestroyProcess(cardQuestion_);
    cardQuestion_ = nullptr;
    return answer;
}

// Writes the report as it is so far. Returns false if the file cannot be written.
bool Benchmark::saveReport() const {
    std::ofstream file(reportFile_);
    for (const std::string& line : report_) {
        file << line << '\n';
    }
    file.flush();
    return file.good();
}

void Benchmark::finish() {
    enter(Stage::kFinished);
    if (saveReport()) {
        retricky::core::logInfo("benchmark", "Wrote the report " + reportFile_.string());
    } else {
        retricky::core::logError("benchmark", "Could not write " + reportFile_.string());
    }
}

} // namespace game_window
