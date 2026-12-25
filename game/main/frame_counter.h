// Counts how many pictures a second the window shows, for the frame rate in its corner.
#pragma once

#include <chrono>
#include <cmath>

namespace game_window {

class FrameCounter {
  public:
    using Time = std::chrono::steady_clock::time_point;

    // Call for each picture the player had not seen yet.
    void pictureShown() {
        ++pictures_;
    }

    // The pictures a second, worked out again twice a second so it can be read.
    int perSecond(Time now) {
        if (started_ == Time{}) {
            started_ = now;
        }
        const std::chrono::duration<double> passed = now - started_;
        if (passed >= kEvery) {
            perSecond_ = static_cast<int>(std::lround(pictures_ / passed.count()));
            pictures_ = 0;
            started_ = now;
        }
        return perSecond_;
    }

  private:
    static constexpr std::chrono::duration<double> kEvery{0.5};

    Time started_{};
    int pictures_ = 0;
    int perSecond_ = 0;
};

} // namespace game_window
