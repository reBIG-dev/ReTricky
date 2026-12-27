#include "hud_parts.h"

#include "retricky/core/guest_memory.h"
#include "retricky/kernel/kernel.h"

#include "simple_test.h"

#include <cstdint>

using retricky::core::GuestMemory;

// The game's memory is a stand-in here.
namespace {
GuestMemory* gameMemory = nullptr;

constexpr std::uint32_t kGame = 0x00300000;
constexpr std::uint32_t kRace = 0x00301000;
constexpr std::uint32_t kOverlays = 0x00302000;
constexpr std::uint32_t kRaceHud = 0x00303000;

// Where the address of the function that draws the countdown is.
constexpr std::uint32_t kCountdownDrawing = 0x0019C5B8;

// Some of the parts on the race HUD's lists.
constexpr std::uint32_t kTime = 0x1;
constexpr std::uint32_t kScore = 0x8;
constexpr std::uint32_t kPlace = 0x200;
constexpr std::uint32_t kTrickPoints = 0x10000;
constexpr std::uint32_t kWholeList = kTime | kScore | kPlace | kTrickPoints;
} // namespace

GuestMemory* retricky::kernel::installedMemory() {
    return gameMemory;
}

namespace {

// The second of the race HUD's three lists has no trick points.
void startRace() {
    GuestMemory& memory = *gameMemory;
    memory.write32(0x001E3C7C, kGame);
    memory.write32(kGame + 0x72C, kRace);
    memory.write32(kRace + 0x38, kOverlays);
    memory.write32(kOverlays + 0x10, kRaceHud);
    memory.write32(kRaceHud + 0x100, kWholeList);
    memory.write32(kRaceHud + 0x104, kWholeList & ~kTrickPoints);
    memory.write32(kRaceHud + 0x108, kWholeList);
}

void leaveRace() {
    gameMemory->write32(kGame + 0x72C, 0);
    hud_parts::applyEachFrame();
}

void frameWith(const hud_parts::Shown& shown) {
    hud_parts::setShown(shown);
    hud_parts::applyEachFrame();
}

std::uint32_t list(int number) {
    return gameMemory->read32(kRaceHud + 0x100 + 4 * static_cast<std::uint32_t>(number));
}

bool countdownIsShown() {
    return gameMemory->read32(kCountdownDrawing) == 0x000CB230;
}

} // namespace

void everythingShowsAtFirst() {
    startRace();
    frameWith({});
    CHECK_EQUAL(list(0), kWholeList);
    CHECK_EQUAL(list(1), kWholeList & ~kTrickPoints);
    CHECK(countdownIsShown());
    leaveRace();
}

void eachPartIsLeftOutByItself() {
    startRace();
    frameWith({.timer = false});
    CHECK_EQUAL(list(0), kScore | kPlace | kTrickPoints);
    CHECK(countdownIsShown());

    frameWith({.score = false});
    CHECK_EQUAL(list(0), kTime | kPlace);
    CHECK_EQUAL(list(1), kTime | kPlace);
    CHECK(countdownIsShown());

    frameWith({.countdown = false});
    CHECK_EQUAL(list(0), kWholeList);
    CHECK_EQUAL(list(1), kWholeList & ~kTrickPoints);
    CHECK(!countdownIsShown());
    leaveRace();
}

void withoutTheHudNothingShows() {
    startRace();
    frameWith({.any = false});
    for (int number = 0; number < 3; ++number) {
        CHECK_EQUAL(list(number), 0u);
    }
    CHECK(!countdownIsShown());

    // Only what the game had on each list comes back.
    frameWith({});
    CHECK_EQUAL(list(0), kWholeList);
    CHECK_EQUAL(list(1), kWholeList & ~kTrickPoints);
    CHECK(countdownIsShown());
    leaveRace();
}

// Its race HUD can be at the same address as the one of the race before.
void theNextRaceHasItsOwnParts() {
    startRace();
    frameWith({.any = false});

    startRace();
    gameMemory->write32(kRaceHud + 0x100, kPlace);
    hud_parts::applyEachFrame();
    CHECK_EQUAL(list(0), 0u);
    frameWith({});
    CHECK_EQUAL(list(0), kPlace);

    frameWith({.any = false});
    leaveRace();
    startRace();
    gameMemory->write32(kRaceHud + 0x100, kTime);
    frameWith({});
    CHECK_EQUAL(list(0), kTime);
    leaveRace();
}

int main() {
    GuestMemory memory;
    memory.commit(0x00190000, 0x70000); // The game's own values.
    memory.commit(kGame, 0x10000);
    gameMemory = &memory;
    memory.write32(kCountdownDrawing, 0x000CB230);

    RUN_TEST(everythingShowsAtFirst);
    RUN_TEST(eachPartIsLeftOutByItself);
    RUN_TEST(withoutTheHudNothingShows);
    RUN_TEST(theNextRaceHasItsOwnParts);
    return simple_test::finish();
}
