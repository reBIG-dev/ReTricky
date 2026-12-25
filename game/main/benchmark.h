// The benchmark (--benchmark): plays its own way into a race, pauses it,
// measures how fast the game is drawn with one setting after another, writes a
// report and closes the game. See docs/game/benchmark.md.
#pragma once

#include "frame_drawer.h"

#include "retricky/settings/game_settings.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

struct SDL_Process;

namespace game_window {

class Benchmark {
  public:
    // playersSettings: those the game started with, for the screen's shape and
    // to measure as they are.
    Benchmark(const retricky::settings::GameSettings& playersSettings,
              std::filesystem::path reportFile, const FrameDrawer& drawer);
    ~Benchmark();

    Benchmark(const Benchmark&) = delete;
    Benchmark& operator=(const Benchmark&) = delete;

    // Call before each picture: presses buttons and changes settings when it
    // is time to. Returns false once the report is written.
    bool prepareNextPicture();

    // Call after each picture.
    void pictureShown();

    // Leaves out the tests still to do.
    void stop();

  private:
    using Clock = std::chrono::steady_clock;
    using Settings = retricky::settings::GameSettings;

    // One line of the report.
    struct Test {
        std::string name;
        Settings settings;
        std::chrono::seconds length{4};
        bool smoothEdges = true;
        bool racing = false; // With the race going on, instead of paused.
    };

    enum class Stage { kGettingIntoRace, kStartingRace, kMeasuring, kFinished };

    void describeTests();
    void addTest(std::string name, const std::function<void(Settings&)>& change);
    void pressEvery(std::chrono::milliseconds time);
    void press(std::uint16_t button, bool a);
    void letGoWhenDue();
    void enter(Stage stage);
    void startTest();
    void finishTest();
    void askCard();
    std::string cardsAnswer();
    bool saveReport() const;
    void finish();

    Settings players_;
    Settings inUse_;
    std::filesystem::path reportFile_;
    const FrameDrawer& drawer_;
    std::vector<Test> tests_;
    std::size_t test_ = 0;
    std::vector<std::string> report_;

    Stage stage_ = Stage::kGettingIntoRace;
    Clock::time_point stageStarted_ = Clock::now();
    Clock::time_point lastPress_ = Clock::now();
    bool pressing_ = false;
    bool pressStartNext_ = true;
    bool paused_ = false;

    // The test being measured.
    Clock::time_point testStarted_;
    Clock::time_point lastPicture_;
    std::vector<double> pictureTimes_; // Milliseconds from each picture to the next.
    double cardWorking_ = 0;           // Milliseconds in all, as are these two.
    double waiting_ = 0;
    double drawing_ = 0;
    PictureTimes lastTimes_;
    SDL_Process* cardQuestion_ = nullptr; // nvidia-smi, while it runs.
};

} // namespace game_window
