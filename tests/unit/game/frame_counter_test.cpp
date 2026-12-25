#include "frame_counter.h"

#include "simple_test.h"

#include <chrono>

using game_window::FrameCounter;
using namespace std::chrono_literals;

void countsThePicturesOfASecond() {
    FrameCounter counter;
    FrameCounter::Time now{1h};
    CHECK_EQUAL(counter.perSecond(now), 0);
    for (int i = 0; i < 72; ++i) {
        counter.pictureShown();
    }
    CHECK_EQUAL(counter.perSecond(now + 400ms), 0); // Not yet: twice a second is enough.
    CHECK_EQUAL(counter.perSecond(now + 500ms), 144);
    CHECK_EQUAL(counter.perSecond(now + 900ms), 144);
    CHECK_EQUAL(counter.perSecond(now + 1000ms), 0); // Nothing new was shown.
}

int main() {
    RUN_TEST(countsThePicturesOfASecond);
    return simple_test::finish();
}
