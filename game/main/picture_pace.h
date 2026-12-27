// When pictures in between two of the game's frames are shown, for more than
// 60 frames a second (see frame_blender.h).
//
// The game hands over a new frame about every 1/60 of a second, and the way to
// it from the frame before is then worked out. After that, until the next one
// is due, the window shows pictures on that way.
#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>

namespace game_window {

class PicturePace {
  public:
    using Seconds = std::chrono::duration<double>;
    using Time = std::chrono::time_point<std::chrono::steady_clock, Seconds>;

    // The game handed over a frame, and the way to it was ready a little later.
    void frameArrived(Time handedOver, Time ready) {
        // Every way starts as long after the frame as the slowest of the last
        // few took to work out, so the pace is the game's and not that of the
        // work.
        delay_ = std::clamp(ready - handedOver, delay_ - kDelayStep, kLongestDelay);
        const Time at = handedOver + delay_;
        const Seconds since = at - lastArrival_;
        lastArrival_ = at;

        if (since > kLongestFrame) {
            // The game was busy, loading for example.
            wayStart_ = at;
            frameTime_ = kGameStep;
            return;
        }

        // The average of the last few frames, so one that is a little early
        // or late does not show as a jerk.
        frameTime_ += (std::max(since, kGameStep) - frameTime_) * kNewFrameShare;
        const Seconds late = at - (wayStart_ + frameTime_);
        const bool nearlyOnTime = std::abs(late.count()) < frameTime_.count() / 4;
        wayStart_ = nearlyOnTime ? at - late * (1 - kNewFrameShare) : at;
    }

    // When the first picture on the way to the last frame is due.
    Time wayStart() const {
        return wayStart_;
    }

    // How far on the way to the last frame a picture shown at this time is:
    // 0 at the frame before it, 1 there.
    float progressAt(Time now) const {
        return static_cast<float>(std::clamp((now - wayStart_) / frameTime_, 0.0, 1.0));
    }

  private:
    // The game moves its world in steps of this length.
    static constexpr Seconds kGameStep{1.0 / 60};
    // After a longer wait, the frame before is too old to go on from.
    static constexpr Seconds kLongestFrame{1.0 / 10};
    // The delay shrinks by no more than this each frame. A longer one than the
    // longest is left out: it was the PC being busy with something else.
    static constexpr Seconds kDelayStep{0.0001};
    static constexpr Seconds kLongestDelay{0.012};
    static constexpr double kNewFrameShare = 0.2;

    Seconds delay_{};
    Time lastArrival_{};
    Time wayStart_{};
    Seconds frameTime_ = kGameStep;
};

} // namespace game_window
