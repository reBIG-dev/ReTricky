#include "always_tricky.h"

#include "retricky/core/guest_memory.h"
#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/kernel.h"

#include "simple_test.h"

#include <bit>
#include <cstdint>

using retricky::core::GuestMemory;

// The game's memory, registers and code are stand-ins here.
namespace {
GuestMemory* gameMemory = nullptr;
RetrickyRegisters registers{};
int timesStarted = 0;
int timesMusicStarted = 0;

constexpr std::uint32_t kGame = 0x00300000;
constexpr std::uint32_t kRace = 0x00301000;
constexpr std::uint32_t kRiders = 0x00302000;
constexpr std::uint32_t kPlayer = 0x00308000;
constexpr std::uint32_t kRival = 0x00310000;
constexpr std::uint32_t kSound = 0x00305000;
constexpr std::uint32_t kRacers = 0x001DE900;
constexpr std::uint32_t kEcxBefore = 1234;
} // namespace

GuestMemory* retricky::kernel::installedMemory() {
    return gameMemory;
}
extern "C" void retricky_read_registers(RetrickyRegisters* out) {
    *out = registers;
}
extern "C" void retricky_write_registers(const RetrickyRegisters* in) {
    registers = *in;
}
extern "C" std::uint32_t retricky_call_guest_function(std::uint32_t address,
                                                      const std::uint32_t* arguments, int count) {
    CHECK_EQUAL(count, 1);

    if (address == 0x000329E0) { // Adds to the boost bar, and starts Tricky mode.
        CHECK_EQUAL(registers.ecx, kPlayer);
        CHECK_EQUAL(arguments[0], std::bit_cast<std::uint32_t>(1.0f));
        ++timesStarted;
    } else {
        CHECK_EQUAL(address, std::uint32_t{0x00115520}); // Its music.
        CHECK_EQUAL(registers.ecx, kSound);
        CHECK_EQUAL(arguments[0], kPlayer);
        ++timesMusicStarted;
    }

    registers = {};
    return 0;
}

namespace {

std::uint32_t lettersOf(std::uint32_t rider) {
    return gameMemory->read32(rider + 0x56A8);
}

void set(std::uint32_t rider, std::uint32_t state, std::uint32_t letters) {
    gameMemory->write32(rider + 0x458, state);
    gameMemory->write32(rider + 0x56A8, letters);
}

// A player and a rival, both riding, without a letter yet.
void startRace() {
    GuestMemory& memory = *gameMemory;
    memory.write32(0x001E3C7C, 0);
    always_tricky::applyEachFrame();
    memory.write32(0x001E3C7C, kGame);
    memory.write32(0x001F82F4, kSound);
    memory.write32(kGame + 0x72C, kRace);
    memory.write32(kRace + 0x1C, kRiders);
    memory.write32(0x001DE8FC, 2);
    memory.write8(kRacers + 0x7D, 0xFF);
    memory.write8(kRacers + 0x98 + 0x7D, 0);
    memory.write32(kRiders + 0xC4, kRival);
    memory.write32(kRiders + 0xC8, kPlayer);
    memory.write32(kRival + 0x494, kRacers);
    memory.write32(kPlayer + 0x494, kRacers + 0x98);
    set(kPlayer, 3, 0);
    set(kRival, 3, 0);
    registers.ecx = kEcxBefore;
    timesStarted = 0;
    timesMusicStarted = 0;
}

} // namespace

void offChangesNothing() {
    always_tricky::setOn(false);
    startRace();
    set(kPlayer, 3, 2);
    always_tricky::applyEachFrame();
    CHECK_EQUAL(lettersOf(kPlayer), 2u);
    CHECK_EQUAL(timesStarted, 0);
}

void onlyThePlayerGetsTheLetters() {
    always_tricky::setOn(true);
    startRace();
    always_tricky::applyEachFrame();
    always_tricky::applyEachFrame();
    CHECK_EQUAL(lettersOf(kPlayer), 6u);
    CHECK_EQUAL(lettersOf(kRival), 0u);
    CHECK_EQUAL(timesStarted, 1);
    CHECK_EQUAL(timesMusicStarted, 0);
    CHECK_EQUAL(registers.ecx, kEcxBefore);
}

void theMusicStartsAgainAfterAnUberTrick() {
    always_tricky::setOn(true);
    startRace();
    always_tricky::applyEachFrame();
    set(kPlayer, 3, 7);
    always_tricky::applyEachFrame();
    CHECK_EQUAL(timesMusicStarted, 0); // Only a frame later.
    always_tricky::applyEachFrame();
    always_tricky::applyEachFrame();
    CHECK_EQUAL(timesMusicStarted, 1);
    CHECK_EQUAL(timesStarted, 1);
}

void switchedOffTheEarnedLettersStay() {
    always_tricky::setOn(true);
    startRace();
    set(kPlayer, 3, 2);
    always_tricky::applyEachFrame();
    set(kPlayer, 3, 7); // One more uber trick.
    always_tricky::setOn(false);
    always_tricky::applyEachFrame();
    always_tricky::applyEachFrame();
    CHECK_EQUAL(lettersOf(kPlayer), 3u);
}

void itStartsAfreshInEveryRace() {
    always_tricky::setOn(true);
    startRace();
    set(kPlayer, 1, 0); // Waiting at the start.
    always_tricky::applyEachFrame();
    CHECK_EQUAL(lettersOf(kPlayer), 0u);
    set(kPlayer, 8, 0); // Off they go.
    always_tricky::applyEachFrame();
    CHECK_EQUAL(timesStarted, 1);
    set(kPlayer, 1, 0); // The race is started again.
    always_tricky::applyEachFrame();
    set(kPlayer, 8, 0);
    always_tricky::applyEachFrame();
    CHECK_EQUAL(timesStarted, 2);
    CHECK_EQUAL(lettersOf(kPlayer), 6u);
    set(kPlayer, 8, 0); // Again, without a frame at the start.
    always_tricky::applyEachFrame();
    set(kPlayer, 3, 7); // One uber trick.
    always_tricky::setOn(false);
    always_tricky::applyEachFrame();
    CHECK_EQUAL(lettersOf(kPlayer), 1u);
}

void ridersStillBeingSetUpAreLeftAlone() {
    always_tricky::setOn(true);
    startRace();
    gameMemory->write32(kPlayer + 0x494, 0);
    always_tricky::applyEachFrame();
    CHECK_EQUAL(lettersOf(kPlayer), 0u);
    gameMemory->write32(kRiders + 0xC8, 0);
    always_tricky::applyEachFrame();
    CHECK_EQUAL(timesStarted, 0);
}

int main() {
    GuestMemory memory;
    memory.commit(0x001D0000, 0x30000); // The game's own values.
    memory.commit(kGame, 0x20000);
    gameMemory = &memory;
    RUN_TEST(offChangesNothing);
    RUN_TEST(onlyThePlayerGetsTheLetters);
    RUN_TEST(theMusicStartsAgainAfterAnUberTrick);
    RUN_TEST(switchedOffTheEarnedLettersStay);
    RUN_TEST(itStartsAfreshInEveryRace);
    RUN_TEST(ridersStillBeingSetUpAreLeftAlone);
    return simple_test::finish();
}
