// Decides how large the parts are that a very large game picture is drawn in.
// See "Large pictures" in docs/graphics/3d-drawing.md.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace game_window {

// From some size on, a graphics card can become many times slower with what it
// draws into: on one PC a picture half as large again took sixty times as
// long. So no part is larger than what that PC draws at full speed. Where the
// limit is can differ from PC to PC, and the game can only see how long the
// card works. So when pictures take very long, smaller parts are tried, and
// kept if they are much faster.
class LargePictureCheck {
  public:
    // The most pixels in one part. A picture with fewer is drawn in one go.
    static constexpr std::uint64_t kUsualPart = 6'500'000;
    static constexpr std::uint64_t kSmallPart = kUsualPart / 2;

    std::uint64_t mostPixels() const {
        return wantsSmaller() ? kSmallPart : kUsualPart;
    }

    // Whether small parts are drawn for now.
    bool wantsSmaller() const {
        return state_ == State::kTryingSmaller || state_ == State::kSmallerIsFaster;
    }

    // Whether that is settled, and not only tried.
    bool smallerIsFaster() const {
        return state_ == State::kSmallerIsFaster;
    }

    // Tells it about a picture just shown that has more than kSmallPart
    // pixels. sinceLast: the time since the picture before. working: how long
    // the graphics card worked in that time. Both are in milliseconds. Returns
    // true if wantsSmaller() or smallerIsFaster() changed.
    bool pictureShown(double sinceLast, double working) {
        if (state_ == State::kSmallerIsFaster) {
            return false;
        }

        if (state_ == State::kUsualIsFine) {
            restedFor_ += sinceLast;
            if (restedFor_ < kRest) {
                return false;
            }

            startCounting(State::kWatching);
        }

        ++pictures_;

        // The card can still be working on pictures drawn the other way.
        if (pictures_ <= kPicturesToSkip) {
            return false;
        }

        working_[static_cast<std::size_t>(pictures_ - kPicturesToSkip - 1)] = working;
        if (pictures_ < kPicturesToSkip + kPicturesToJudge) {
            return false;
        }

        // The middle one: a single long stop, as while something loads, says
        // nothing about the others. An average would be spoilt by it.
        const auto middle = working_.begin() + kPicturesToJudge / 2;
        std::nth_element(working_.begin(), middle, working_.end());

        const double each = *middle;
        if (state_ == State::kWatching) {
            const bool slow = each > kSlow;
            usualTook_ = each;
            startCounting(slow ? State::kTryingSmaller : State::kWatching);
            return slow;
        }

        restedFor_ = 0;
        startCounting(each < usualTook_ * kMuchFaster ? State::kSmallerIsFaster
                                                      : State::kUsualIsFine);
        return true;
    }

  private:
    enum class State { kWatching, kTryingSmaller, kSmallerIsFaster, kUsualIsFine };

    static constexpr int kPicturesToSkip = 4;
    static constexpr int kPicturesToJudge = 9;
    static constexpr double kSlow = 30;        // Milliseconds of work for one picture.
    static constexpr double kMuchFaster = 0.5; // Of the time the usual parts took.
    static constexpr double kRest = 30'000;    // Milliseconds before looking again.

    void startCounting(State state) {
        state_ = state;
        pictures_ = 0;
    }

    State state_ = State::kWatching;
    int pictures_ = 0;
    std::array<double, kPicturesToJudge> working_{};
    double usualTook_ = 0;
    double restedFor_ = 0;
};

} // namespace game_window
