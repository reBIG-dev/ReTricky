#include "game_cheats.h"

#include "retricky/core/guest_memory.h"
#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/kernel.h"

#include "simple_test.h"

#include <cstdint>

using game_cheats::Snowfall;
using retricky::core::GuestMemory;

// The game's memory, registers and code are stand-ins here.
namespace {
GuestMemory* gameMemory = nullptr;
RetrickyRegisters registers{};
int timesFogSet = 0;

constexpr std::uint32_t kGame = 0x00300000;
constexpr std::uint32_t kRace = 0x00301000;
constexpr std::uint32_t kRules = 0x00302000;
constexpr std::uint32_t kFallingSnow = 0x00303000;
constexpr std::uint32_t kDrawing = 0x00304000;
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
extern "C" std::uint32_t retricky_call_guest_function(std::uint32_t address, const std::uint32_t*,
                                                      int) {
    CHECK_EQUAL(address, std::uint32_t{0x000FD3E0}); // Sets the course's fog.
    CHECK_EQUAL(registers.ecx, kDrawing);
    ++timesFogSet;
    return 0;
}

namespace {

bool snowing() {
    return gameMemory->read8(kRace + 0x78) != 0;
}

// The game starts to set up a race, always at the same address.
void beginSettingUp() {
    GuestMemory& memory = *gameMemory;
    memory.write32(0x001E3C7C, kGame);
    memory.write32(kGame + 0x720, kDrawing);
    memory.write32(kGame + 0x72C, kRace);
    memory.write32(kRules + 0x7C, 1); // One player.
    memory.write32(kRace + 0x1C, kRules);
    memory.write8(kRace + 0x78, 0);
    memory.write32(kRace + 0x80, 0);
}

// It rolls no snow, makes the falling snow and goes on to its wind.
void rollNoSnow() {
    gameMemory->write8(kRace + 0x78, 0);
    gameMemory->write32(kRace + 0x80, kFallingSnow);
    game_cheats::applySnowfall(kRace);
}

void startRace(Snowfall snowfall) {
    gameMemory->write32(0x001E3C7C, 0);
    game_cheats::applyEachFrame();
    game_cheats::setSnowfall(snowfall);
    beginSettingUp();
    rollNoSnow();
    timesFogSet = 0;
}

} // namespace

void itSnowsWhenAsked() {
    startRace(Snowfall::kAlways);
    CHECK_EQUAL(snowing(), true);
    game_cheats::applyEachFrame();
    CHECK_EQUAL(timesFogSet, 0); // The game sets it itself as it loads.
}

void aChoiceDuringTheRaceCountsAtOnce() {
    startRace(Snowfall::kByChance);
    game_cheats::applyEachFrame();
    CHECK_EQUAL(snowing(), false);
    game_cheats::setSnowfall(Snowfall::kAlways);
    game_cheats::applyEachFrame();
    CHECK_EQUAL(snowing(), true);
    CHECK_EQUAL(timesFogSet, 1);
}

// The game crashed here: setting the fog reads the falling snow.
void aRaceBeingSetUpWhereTheLastOneWasIsLeftAlone() {
    startRace(Snowfall::kAlways);
    game_cheats::applyEachFrame();
    beginSettingUp(); // Straight on to the next race.
    game_cheats::applyEachFrame();
    CHECK_EQUAL(timesFogSet, 0);
    CHECK_EQUAL(snowing(), false);
    CHECK_EQUAL(game_cheats::courseLoaded(), false);
    rollNoSnow();
    game_cheats::applyEachFrame();
    CHECK_EQUAL(timesFogSet, 0);
    CHECK_EQUAL(snowing(), true);
    CHECK_EQUAL(game_cheats::courseLoaded(), true);
}

int main() {
    GuestMemory memory;
    memory.commit(0x001C0000, 0x40000); // The game's own values.
    memory.commit(kGame, 0x10000);
    gameMemory = &memory;
    RUN_TEST(itSnowsWhenAsked);
    RUN_TEST(aChoiceDuringTheRaceCountsAtOnce);
    RUN_TEST(aRaceBeingSetUpWhereTheLastOneWasIsLeftAlone);
    return simple_test::finish();
}
