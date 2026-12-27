// Keeps the frame rate steady by drawing with fewer pixels when the graphics
// card cannot keep up (display.steady_frame_rate). See "Steady frame rate" in
// docs/graphics/3d-drawing.md.
#pragma once

#include <algorithm>
#include <cmath>

namespace game_window {

class SteadyFrameRate {
  public:
    // The lowest render scale it goes down to, in percent, unless the player
    // chose a lower one.
    static constexpr int kLowestScale = 75;

    // chosenScale: the render scale the player chose, in percent.
    explicit SteadyFrameRate(int chosenScale) : chosen_(chosenScale), scale_(chosenScale) {}

    // The render scale the player chose, in percent.
    int chosenScale() const {
        return chosen_;
    }

    // The render scale to draw with now, in percent.
    int scale() const {
        return scale_;
    }

    // Tells it about the picture just shown. All times are in milliseconds.
    // sinceLast: the time since the picture before.
    // working: how long the graphics card worked in that time.
    // wanted: the time one picture may take at the wanted frame rate.
    // Returns true if the scale has changed.
    bool pictureShown(double sinceLast, double working, double wanted) {
        if (sinceLast > kPause) {
            // The game was loading. What comes next may be easier to draw.
            startCounting();
            return changeTo(static_cast<int>(scale_ * kStepUp));
        }

        ++pictures_;
        elapsed_ += sinceLast;
        working_ += working;
        if (pictures_ < kPicturesToJudge || elapsed_ < kTimeToJudge) {
            return false;
        }

        const double each = elapsed_ / pictures_;
        const double workEach = working_ / pictures_;
        const bool late = each > wanted * kLate;
        const bool cardIsBusy = working_ > elapsed_ * kBusy;
        const double judged = elapsed_;
        startCounting();

        if (late && cardIsBusy) {
            if (wentUp_) {
                roomNeeded_ *= kLongerNextTime; // Going up was a mistake.
            }

            wentUp_ = false;
            roomFor_ = 0;

            // The work grows with the number of pixels: the scale squared. One
            // bad moment should not take away too much, so it goes down in steps.
            const double change = std::max(std::sqrt(wanted / each), kStepDown);
            return changeTo(static_cast<int>(std::lround(scale_ * change)));
        }

        const bool room = scale_ < chosen_ && workEach * kStepUp * kStepUp < wanted * kRoom;
        roomFor_ = room ? roomFor_ + judged : 0;
        if (roomFor_ < roomNeeded_) {
            return false;
        }

        wentUp_ = true;
        roomFor_ = 0;
        return changeTo(static_cast<int>(std::ceil(scale_ * kStepUp)));
    }

  private:
    static constexpr double kPause = 1000;
    static constexpr double kTimeToJudge = 500;
    static constexpr int kPicturesToJudge = 5;
    static constexpr double kLate = 1.06; // This much slower than wanted is too slow.
    static constexpr double kBusy = 0.9;  // The card worked this much of the time.
    static constexpr double kStepDown = 0.7;
    static constexpr double kStepUp = 1.25;
    static constexpr int kStep = 5; // Scales are whole multiples of this.
    // It goes up when the card would need no more than this much of the time
    // for the larger picture, and that has been so for a while.
    static constexpr double kRoom = 0.6;
    static constexpr double kFirstRoomNeeded = 4000;
    static constexpr double kLongerNextTime = 4;

    void startCounting() {
        pictures_ = 0;
        elapsed_ = 0;
        working_ = 0;
    }

    bool changeTo(int scale) {
        const int lowest = std::min(kLowestScale, chosen_);
        const int before = scale_;
        scale_ = scale >= chosen_ ? chosen_ : std::max(scale / kStep * kStep, lowest);
        return scale_ != before;
    }

    int chosen_;
    int scale_;
    int pictures_ = 0;
    double elapsed_ = 0;
    double working_ = 0;
    double roomFor_ = 0;                   // How long there has been room to go up.
    double roomNeeded_ = kFirstRoomNeeded; // How long there must be.
    bool wentUp_ = false;                  // The last change was up, for having room.
};

} // namespace game_window
