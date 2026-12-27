#include "always_boost.h"

#include "retricky/core/guest_memory.h"
#include "retricky/kernel/kernel.h"

#include "simple_test.h"

#include <bit>
#include <cstdint>

using retricky::core::GuestMemory;

// The game's memory is a stand-in here.
namespace {
GuestMemory* gameMemory = nullptr;

constexpr std::uint32_t kGame = 0x00300000;
constexpr std::uint32_t kRace = 0x00301000;
constexpr std::uint32_t kRiders = 0x00302000;
constexpr std::uint32_t kPlayer = 0x00308000;
constexpr std::uint32_t kRival = 0x00310000;
constexpr std::uint32_t kRacers = 0x001DE900;

constexpr std::uint32_t kWaiting = 1; // A rider's state at the start.
constexpr std::uint32_t kRiding = 3;
} // namespace

GuestMemory* retricky::kernel::installedMemory() {
    return gameMemory;
}

namespace {

float boostOf(std::uint32_t rider) {
    return std::bit_cast<float>(gameMemory->read32(rider + 0x1C));
}

void setBoost(std::uint32_t rider, float boost) {
    gameMemory->write32(rider + 0x1C, std::bit_cast<std::uint32_t>(boost));
}

// A player and a rival, both riding with some boost left.
void startRace() {
    GuestMemory& memory = *gameMemory;
    memory.write32(0x001E3C7C, kGame);
    memory.write32(kGame + 0x72C, kRace);
    memory.write32(kRace + 0x1C, kRiders);
    memory.write32(0x001DE8FC, 2);

    memory.write8(kRacers + 0x7D, 0xFF);
    memory.write8(kRacers + 0x98 + 0x7D, 0);
    memory.write32(kRiders + 0xC4, kRival);
    memory.write32(kRiders + 0xC8, kPlayer);
    memory.write32(kRival + 0x494, kRacers);
    memory.write32(kPlayer + 0x494, kRacers + 0x98);

    memory.write32(kPlayer + 0x458, kRiding);
    memory.write32(kRival + 0x458, kRiding);
    memory.write32(kPlayer + 0x24, 0); // Seconds left of Tricky mode.
    setBoost(kPlayer, 0.25f);
    setBoost(kRival, 0.25f);
}

} // namespace

void offChangesNothing() {
    always_boost::setOn(false);
    startRace();
    always_boost::applyEachFrame();
    CHECK_EQUAL(boostOf(kPlayer), 0.25f);
}

void onlyThePlayersBarStaysFull() {
    always_boost::setOn(true);
    startRace();
    always_boost::applyEachFrame();
    CHECK_EQUAL(boostOf(kPlayer), 1.0f);
    CHECK_EQUAL(boostOf(kRival), 0.25f);
    CHECK_EQUAL(gameMemory->read32(kPlayer + 0x24), 0u); // No Tricky mode.

    setBoost(kPlayer, 0.0f); // Boosting, or a crash.
    always_boost::applyEachFrame();
    CHECK_EQUAL(boostOf(kPlayer), 1.0f);
}

void itCanBeSwitchedWhileRacing() {
    always_boost::setOn(true);
    startRace();
    always_boost::applyEachFrame();

    always_boost::setOn(false);
    setBoost(kPlayer, 0.9f);
    always_boost::applyEachFrame();
    CHECK_EQUAL(boostOf(kPlayer), 0.9f);

    always_boost::setOn(true);
    always_boost::applyEachFrame();
    CHECK_EQUAL(boostOf(kPlayer), 1.0f);
}

void nothingHappensBeforeTheStart() {
    always_boost::setOn(true);
    startRace();
    gameMemory->write32(kPlayer + 0x458, kWaiting);
    always_boost::applyEachFrame();
    CHECK_EQUAL(boostOf(kPlayer), 0.25f);
}

int main() {
    GuestMemory memory;
    memory.commit(0x001D0000, 0x30000); // The game's own values.
    memory.commit(kGame, 0x20000);
    gameMemory = &memory;

    RUN_TEST(offChangesNothing);
    RUN_TEST(onlyThePlayersBarStaysFull);
    RUN_TEST(itCanBeSwitchedWhileRacing);
    RUN_TEST(nothingHappensBeforeTheStart);
    return simple_test::finish();
}
