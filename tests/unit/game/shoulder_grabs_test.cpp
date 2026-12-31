#include "shoulder_grabs.h"

#include "retricky/core/guest_memory.h"
#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/kernel.h"

#include "simple_test.h"

#include <array>
#include <cstdint>

using retricky::core::GuestMemory;

// The game's memory is a stand-in here, and nothing calls its code.
namespace {
GuestMemory* gameMemory = nullptr;

constexpr std::uint32_t kGame = 0x00300000;
constexpr std::uint32_t kRace = 0x00301000;
constexpr std::uint32_t kRiders = 0x00302000;
constexpr std::uint32_t kPlayer = 0x00303000;
constexpr std::uint32_t kRacer = 0x00304000;
constexpr std::uint32_t kButtons = 0x00305000;
constexpr std::uint32_t kLessons = 0x00306000;
constexpr std::uint32_t kRecording = 0x00307000;
constexpr std::uint32_t kTexts = 0x00308000;
constexpr std::uint32_t kText = 0x0030C000;

constexpr std::uint32_t kPressed = 0x8;
constexpr std::uint32_t kLookedAt = 0xAC;
constexpr std::uint32_t kShown = 0x1D0;
constexpr std::uint32_t kLessonsPressed = 0xC8;
constexpr std::uint32_t kLessonsLookedAt = 0x16C;

constexpr std::uint32_t kNone = 0xFFFFFFFF;
constexpr std::uint32_t kY = 0x20;
constexpr std::uint32_t kL2 = 0x200;
constexpr std::uint32_t kR2 = 0x400;
constexpr std::uint32_t kR1 = 0x2000000; // The Xbox's Black.
constexpr std::uint32_t kL1 = 0x4000000; // Its White.
constexpr std::uint32_t kX = 0x10;
constexpr std::uint32_t kB = 0x40;
constexpr std::uint32_t kBoost = kX | kB;
constexpr std::uint32_t kBoostAction = 0x1D;
constexpr std::uint32_t kTweakAction = 0x20;
constexpr std::uint32_t kLateTrickAction = 0x21;
constexpr std::uint32_t kActions = 0x29;

constexpr std::uint32_t kGrabs = 15;
constexpr std::array<std::uint32_t, kGrabs> kXboxGrabs = {
    kL2,   kY,    kR2,   kL2 | kR2, kY | kR2, kY | kL2, kNone,         kNone,
    kNone, kNone, kNone, kNone,     kNone,    kNone,    kY | kL2 | kR2};

// The rider's grabs are numbered backwards from 20, so that a mix-up of the
// order and the numbers shows.
constexpr std::uint32_t grabNumber(std::uint32_t combination) {
    return 20 - combination;
}
} // namespace

GuestMemory* retricky::kernel::installedMemory() {
    return gameMemory;
}
extern "C" void retricky_read_registers(RetrickyRegisters*) {}
extern "C" void retricky_write_registers(const RetrickyRegisters*) {}

namespace {

// Fills in the buttons the Xbox version starts with.
void writeXboxButtons(std::uint32_t pressed, std::uint32_t lookedAt) {
    for (std::uint32_t action = 0; action < kActions; ++action) {
        gameMemory->write32(pressed + 4 * action, kNone);
        if (lookedAt != 0) {
            gameMemory->write32(lookedAt + 4 * action, kNone);
        }
    }

    for (std::uint32_t i = 0; i < kGrabs; ++i) {
        gameMemory->write32(pressed + 4 * grabNumber(i), kXboxGrabs[i]);
        if (lookedAt != 0) {
            gameMemory->write32(lookedAt + 4 * grabNumber(i), kXboxGrabs[i] | kY | kL2 | kR2);
        }
    }

    gameMemory->write32(pressed + 4 * kBoostAction, kBoost);
    gameMemory->write32(pressed + 4 * kTweakAction, kBoost);
    gameMemory->write32(pressed + 4 * kLateTrickAction, kR1);
    if (lookedAt != 0) {
        gameMemory->write32(lookedAt + 4 * kBoostAction, kBoost);
        gameMemory->write32(lookedAt + 4 * kTweakAction, kBoost);
        gameMemory->write32(lookedAt + 4 * kLateTrickAction, kR1);
    }
}

void startRace(bool lessons) {
    gameMemory->write32(0x001E3C7C, kGame);
    gameMemory->write32(kGame + 0x72C, kRace);
    gameMemory->write32(kRace + 0x1C, kRiders);
    gameMemory->write32(kRace + 0x34, lessons ? kLessons : 0);
    gameMemory->write32(kLessons, 0x00189E10);
    gameMemory->write32(kLessons + 0xC, 0);
    gameMemory->write32(kLessons + 0x458, kRecording);
    gameMemory->write32(kRiders + 0x7C, 1);
    gameMemory->write32(kRiders + 0x8C, kPlayer);
    gameMemory->write32(kRiders + 0x6C, kButtons);
    gameMemory->write32(kPlayer + 0xD24, kRacer);

    for (std::uint32_t i = 0; i < kGrabs; ++i) {
        gameMemory->write32(0x001B65E0 + i * 0x10, grabNumber(i));
    }

    writeXboxButtons(kButtons + kPressed, kButtons + kLookedAt);
    writeXboxButtons(kButtons + kShown, 0);
    writeXboxButtons(kLessons + kLessonsPressed, kLessons + kLessonsLookedAt);
}

// Which combination the held buttons make, as the game decides it.
std::uint32_t combinationFor(std::uint32_t held) {
    for (std::uint32_t i = 0; i < kGrabs; ++i) {
        const std::uint32_t at = 4 * grabNumber(i);
        if ((held & gameMemory->read32(kButtons + kLookedAt + at)) ==
            gameMemory->read32(kButtons + kPressed + at)) {
            return i;
        }
    }
    return kGrabs;
}

std::uint32_t pressedFor(std::uint32_t action) {
    return gameMemory->read32(kButtons + kPressed + 4 * action);
}

void everyCombinationIsAGrab() {
    startRace(false);
    shoulder_grabs::applyEachFrame();

    // In the order of the PS2 version's btnmap0.dat.
    constexpr std::array<std::uint32_t, kGrabs> kCombinations = {
        kL2,
        kR1,
        kR2,
        kL1,
        kR1 | kR2,
        kL1 | kL2,
        kR2 | kL1,
        kR2 | kL2,
        kR1 | kL1,
        kL2 | kR1,
        kL1 | kR1 | kR2,
        kR1 | kR2 | kL2,
        kR1 | kL1 | kL2,
        kR2 | kL1 | kL2,
        kL1 | kL2 | kR1 | kR2,
    };

    for (std::uint32_t i = 0; i < kGrabs; ++i) {
        CHECK(combinationFor(kCombinations[i]) == i);
        CHECK(combinationFor(kCombinations[i] | kBoost) == i);
    }

    CHECK(combinationFor(0) == kGrabs);
    CHECK(combinationFor(kY) == kGrabs);
    CHECK(pressedFor(kLateTrickAction) == kY);
}

void onlySquareBoosts() {
    startRace(false);
    shoulder_grabs::applyEachFrame();
    for (const std::uint32_t action : {kBoostAction, kTweakAction}) {
        CHECK(pressedFor(action) == kX);
        CHECK(gameMemory->read32(kButtons + kShown + 4 * action) == kX);
    }
}

// Plays a demonstration of one picture, and returns the buttons it holds.
std::uint32_t demonstrated(std::uint32_t recorded) {
    startRace(true);
    gameMemory->write32(kLessons + 0xC, 5);
    gameMemory->write32(kRecording + 0x4, 1);
    gameMemory->write32(kRecording + 0x24, 0);
    gameMemory->write32(kRecording + 0x28, recorded);
    shoulder_grabs::applyEachFrame();
    shoulder_grabs::applyEachFrame(); // Must not change them again.
    CHECK(gameMemory->read32(kRecording + 0x24) == 0);
    return gameMemory->read32(kRecording + 0x28);
}

void demonstrationsUseTheNewButtons() {
    constexpr std::uint32_t kLeft = 0x8;
    CHECK(demonstrated(kLeft | kY | kX) == (kLeft | kR1 | kX));
    CHECK(combinationFor(kR1) == 1);
    CHECK(demonstrated(kL2 | kR2) == kL1);
    CHECK(demonstrated(kY | kL2 | kR2) == (kL1 | kL2 | kR1 | kR2));
    CHECK(combinationFor(kL1) == 3);
    // The player's own buttons are ready for afterwards.
    CHECK(demonstrated(0) == 0);
    CHECK(gameMemory->read32(kLessons + kLessonsPressed + 4 * grabNumber(1)) == kR1);
}

void oneBoostButtonHasOneText() {
    startRace(false);
    gameMemory->write32(kGame + 0x50, kTexts);
    gameMemory->write32(kTexts + 0x14, 0x4C434F4C);
    gameMemory->write32(kTexts + 0x24 + 4 * 3219, kText - kTexts - 0x14);
    gameMemory->write16(kText, 't');
    shoulder_grabs::applyEachFrame();
    CHECK(gameMemory->read16(kText) == 0);
    gameMemory->write16(kText, 't'); // The game loads its texts again.
    shoulder_grabs::applyEachFrame();
    CHECK(gameMemory->read16(kText) == 0);
    gameMemory->write32(kGame + 0x50, 0);
}

void theLessonsUseTheNewButtonsOtherwise() {
    startRace(true);
    shoulder_grabs::applyEachFrame();
    CHECK(combinationFor(kL1) == 3);
    CHECK(gameMemory->read32(kLessons + kLessonsPressed + 4 * grabNumber(3)) == kL1);
}

// What the game finds pressed for an action while these buttons are held.
bool isPressed(std::uint32_t action, std::uint32_t held) {
    const std::uint32_t pressed = pressedFor(action);
    return pressed != kNone && (pressed & held) != 0;
}

void triangleCanBeFreedAndPutBack() {
    constexpr std::uint32_t kEyesViewAction = 0x1F;
    constexpr std::uint32_t kEveryButton = 0x07FFFFFF;
    // The first set of controls has late tricks on it, the second the view from the rider's eyes.
    for (const std::uint32_t modifier : {kLateTrickAction, kEyesViewAction}) {
        startRace(false);
        const std::uint32_t other =
            modifier == kLateTrickAction ? kEyesViewAction : kLateTrickAction;
        gameMemory->write32(kButtons + kPressed + 4 * other, kNone);
        gameMemory->write32(kButtons + kPressed + 4 * modifier, kR1);
        shoulder_grabs::applyEachFrame();
        CHECK(isPressed(modifier, kY));

        std::array<std::uint32_t, 2 * kActions> before{};
        for (std::uint32_t i = 0; i < before.size(); ++i) {
            before[i] = gameMemory->read32(kButtons + kPressed + 4 * i);
        }
        for (int time = 0; time < 3; ++time) {
            shoulder_grabs::setModifierIsFree(true);
            shoulder_grabs::applyEachFrame();
            shoulder_grabs::applyEachFrame();
            CHECK(!isPressed(modifier, kEveryButton));
            CHECK(!isPressed(other, kEveryButton));
            CHECK(isPressed(kBoostAction, kX));
            CHECK(combinationFor(kR1) == 1);

            shoulder_grabs::setModifierIsFree(false);
            shoulder_grabs::applyEachFrame();
            for (std::uint32_t i = 0; i < before.size(); ++i) {
                CHECK(gameMemory->read32(kButtons + kPressed + 4 * i) == before[i]);
            }
        }
    }

    // Also when it is free before the race.
    shoulder_grabs::setModifierIsFree(true);
    startRace(false);
    shoulder_grabs::applyEachFrame();
    CHECK(!isPressed(kLateTrickAction, kEveryButton));
    shoulder_grabs::setModifierIsFree(false);
}

void ridersStillBeingSetUpAreLeftAlone() {
    startRace(false);
    gameMemory->write32(kRiders + 0x7C, 0);
    gameMemory->write32(kRiders + 0x8C, 0xBD6B4C12);
    shoulder_grabs::applyEachFrame();
    CHECK(pressedFor(grabNumber(1)) == kY);
}

void nothingHappensOutsideRaces() {
    startRace(false);
    gameMemory->write32(kGame + 0x72C, 0);
    shoulder_grabs::applyEachFrame();
    CHECK(pressedFor(grabNumber(1)) == kY);
}

} // namespace

int main() {
    GuestMemory memory;
    memory.commit(0x00180000, 0x80000); // The game's own values.
    memory.commit(kGame, 0xD000);
    gameMemory = &memory;
    RUN_TEST(everyCombinationIsAGrab);
    RUN_TEST(onlySquareBoosts);
    RUN_TEST(demonstrationsUseTheNewButtons);
    RUN_TEST(oneBoostButtonHasOneText);
    RUN_TEST(theLessonsUseTheNewButtonsOtherwise);
    RUN_TEST(triangleCanBeFreedAndPutBack);
    RUN_TEST(ridersStillBeingSetUpAreLeftAlone);
    RUN_TEST(nothingHappensOutsideRaces);
    return simple_test::finish();
}
