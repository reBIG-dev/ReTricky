#include "rider_stats.h"

#include "retricky/core/guest_memory.h"
#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/kernel.h"

#include "simple_test.h"

#include <cstdint>
#include <initializer_list>
#include <string>

using retricky::core::GuestMemory;

extern "C" {
void replaced_AverageStats(void);
void replaced_StatsForBars(void);
std::uint32_t retricky_rider_stat(std::uint32_t address, std::uint32_t most);
float retricky_rider_speed(std::uint32_t rider, float speed);
}

// The game's memory, registers and code are stand-ins here.
namespace {
GuestMemory* gameMemory = nullptr;
RetrickyRegisters registers{};
int timesStatsScreenFilled = 0;
int timesSetUpAgain = 0;

void setUpAgain(std::uint32_t slot, std::uint32_t racer);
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
                                                      const std::uint32_t* arguments, int) {
    if (address == 0x00072BD0) {
        setUpAgain(arguments[0], arguments[1]);
        return 0;
    }

    CHECK_EQUAL(address, std::uint32_t{0x00069BD0});
    ++timesStatsScreenFilled;
    return 0;
}

namespace {

constexpr std::uint32_t kMaxAttributes = 0x001E13AB;
constexpr std::uint32_t kPlayers = 0x001DBF50;
constexpr std::uint32_t kSlot = kPlayers + 0x3344;
constexpr std::uint32_t kForPlayer = 0x00072E31;
constexpr std::uint32_t kForRival = 0x000730D2;
constexpr std::uint32_t kHighest = 0x5A585855; // 85, 88, 88 and 90 percent.
constexpr std::uint32_t kAll100 = 0x64646464;

// Places of our own in the game's memory, for what its functions are given.
constexpr std::uint32_t kStack = 0x00300000;
constexpr std::uint32_t kOut = 0x00301000;
constexpr std::uint32_t kRider = 0x00302000;
constexpr std::uint32_t kSaved = 0x00303000;
constexpr std::uint32_t kBoard = 0x00304000;
constexpr std::uint32_t kDetailedStats = kRider + 0x0C;
constexpr std::uint32_t kHighestStats = kRider + 0x1C;

void call(void (*function)(), std::uint32_t returnAddress, std::uint32_t ecx,
          std::initializer_list<std::uint32_t> arguments) {
    registers.ecx = ecx;
    registers.esp = kStack;
    std::uint32_t address = kStack;
    gameMemory->write32(address, returnAddress);
    for (const std::uint32_t argument : arguments) {
        address += 4;
        gameMemory->write32(address, argument);
    }
    function();
    CHECK_EQUAL(registers.esp, address + 4); // It took its arguments off.
}

void setUpRider(std::uint32_t returnAddress) {
    call(replaced_AverageStats, returnAddress, 0, {kOut, kDetailedStats});
}

// The game's function that sets up a player's rider: it writes all about the rider,
// and as the stats, here, the highest one there is.
void setUpAgain(std::uint32_t slot, std::uint32_t racer) {
    ++timesSetUpAgain;
    CHECK_EQUAL(slot, kSlot);
    const RetrickyRegisters before = registers;
    setUpRider(kForPlayer);
    registers = before;
    for (std::uint32_t i = 0; i < 0x98; ++i) {
        gameMemory->write8(racer + i, gameMemory->read8(kHighestStats));
    }
}

// Everything off, one player, and a rider and a board to look at.
void startAgain() {
    rider_stats::setFullStats(false);
    rider_stats::setBrokenStats(0);
    rider_stats::applyEachFrame();
    GuestMemory& memory = *gameMemory;

    // Which detailed stats make up each stat, as in the game.
    constexpr std::uint32_t kParts[4][4] = {
        {2, 3, 5, 16}, {2, 0, 11, 16}, {2, 4, 8, 16}, {3, 6, 12, 15}};
    for (std::uint32_t stat = 0; stat < 4; ++stat) {
        for (std::uint32_t i = 0; i < 4; ++i) {
            memory.write32(0x001B87A8 + 16 * stat + 4 * i, kParts[stat][i]);
        }
    }

    for (std::uint8_t i = 0; i < 16; ++i) {
        memory.write8(kDetailedStats + i, static_cast<std::uint8_t>(10 + i));
    }

    memory.write32(kHighestStats, kHighest);
    for (std::uint32_t slot = 0; slot < 4; ++slot) {
        memory.write8(kSlot + slot * 0x44, slot == 0 ? 0 : 0xFF);
    }

    memory.write32(kSlot + 0x14, kRider);
    memory.write32(kSlot + 0x18, kSaved);
    for (std::uint32_t stat = 0; stat < 4; ++stat) {
        memory.write8(kSaved + 0x10 + stat, static_cast<std::uint8_t>(20 + stat));
        memory.write8(kBoard + 0x10 + stat, 90);
        memory.write32(kPlayers + 0x3AC8 + 4 * stat, 36); // Highest.
        memory.write32(kPlayers + 0x3B08 + 4 * stat, 18); // When the screen opened.
    }

    timesStatsScreenFilled = 0;
}

void checkBars(std::uint32_t before, std::uint32_t now, std::uint32_t board,
               std::uint32_t highest) {
    call(replaced_StatsForBars, 0x0006C93A, kPlayers, {kSlot, kBoard, kOut});
    CHECK_EQUAL(gameMemory->read32(kOut), before);
    CHECK_EQUAL(gameMemory->read32(kOut + 4), now);
    CHECK_EQUAL(gameMemory->read32(kOut + 8), board);
    CHECK_EQUAL(gameMemory->read32(kOut + 12), highest);
}

} // namespace

void theAveragesAreTheGames() {
    startAgain();
    setUpRider(kForPlayer);
    CHECK_EQUAL(gameMemory->read8(kOut), 14);     // Of 13 and 15.
    CHECK_EQUAL(gameMemory->read8(kOut + 1), 15); // Of 10 and 21.
    CHECK_EQUAL(gameMemory->read8(kOut + 2), 16); // Of 14 and 18.
    CHECK_EQUAL(gameMemory->read8(kOut + 3), 21); // Of 16, 22 and 25.
}

void withTheCheatsOffNothingChanges() {
    startAgain();
    setUpRider(kForPlayer);
    rider_stats::applyEachFrame();
    CHECK_EQUAL(gameMemory->read8(kMaxAttributes), 0);
    CHECK_EQUAL(gameMemory->read32(kHighestStats), kHighest);
    checkBars(18, 20, 9, 45);

    // The game's own button code still works.
    gameMemory->write8(kMaxAttributes, 1);
    setUpRider(kForRival);
    rider_stats::applyEachFrame();
    CHECK_EQUAL(gameMemory->read8(kMaxAttributes), 1);
    gameMemory->write8(kMaxAttributes, 0);
}

void fullStatsAreTheRidersOwnHighest() {
    startAgain();
    rider_stats::setFullStats(true);
    rider_stats::applyEachFrame();
    CHECK_EQUAL(gameMemory->read8(kMaxAttributes), 1);
    CHECK_EQUAL(timesStatsScreenFilled, 1);
    checkBars(18, 36, 9, 45);
    setUpRider(kForPlayer);
    CHECK_EQUAL(gameMemory->read32(kHighestStats), kHighest);

    rider_stats::setFullStats(false);
    rider_stats::applyEachFrame();
    CHECK_EQUAL(gameMemory->read8(kMaxAttributes), 0);
    checkBars(18, 20, 9, 45);
}

void brokenStatsUpTo50Points() {
    startAgain();
    rider_stats::setFullStats(true);
    rider_stats::setBrokenStats(50);
    rider_stats::applyEachFrame();
    checkBars(41, 41, 9, 50);
    setUpRider(kForPlayer);
    CHECK_EQUAL(gameMemory->read32(kHighestStats), kAll100);
    // Put back, as they also limit the points a player earns.
    rider_stats::applyEachFrame();
    CHECK_EQUAL(gameMemory->read32(kHighestStats), kHighest);

    // 43 points are 86 percent: more than the first stat's 85, less than the
    // others, which stay. The bars are already at 45 here, so they stay too.
    rider_stats::setBrokenStats(43);
    checkBars(36, 36, 9, 45);
    setUpRider(kForPlayer);
    CHECK_EQUAL(gameMemory->read32(kHighestStats), std::uint32_t{0x5A585856});

    // Switched off, they stay until the next race is set up.
    rider_stats::setBrokenStats(0);
    CHECK(rider_stats::raceHasBrokenStats());
    setUpRider(kForPlayer);
    CHECK(!rider_stats::raceHasBrokenStats());
}

void aChangeCountsAfterARestart() {
    startAgain();
    constexpr std::uint32_t kGame = 0x00301400;
    constexpr std::uint32_t kRace = 0x00301C00;
    constexpr std::uint32_t kRiders = 0x00301D00;
    constexpr std::uint32_t kObject = 0x00302800;
    constexpr std::uint32_t kRacer = kPlayers + 0x29B0;
    constexpr std::uint32_t kOneStat = kRacer + 0x0E;
    constexpr std::uint32_t kJustBeforeStats = kRacer + 0x0D;
    constexpr std::uint32_t kJustAfterStats = kRacer + 0x1E;
    GuestMemory& memory = *gameMemory;
    memory.write32(0x001E3C7C, kGame);
    memory.write32(kGame + 0x72C, kRace);
    memory.write32(kRace + 0x1C, kRiders);
    memory.write32(kRiders + 0xC4, kObject);
    memory.write32(kObject + 0x494, kRacer);
    memory.write32(0x001DE8FC, 1);
    memory.write8(kRacer + 0x7D, 0);
    memory.write8(kJustBeforeStats, 7);
    memory.write8(kJustAfterStats, 7);
    memory.write8(kOneStat, 50);
    registers.esp = kStack + 0x400;
    timesSetUpAgain = 0;
    setUpRider(kForPlayer);

    rider_stats::setFullStats(true);
    rider_stats::setBrokenStats(200);
    rider_stats::applyEachFrame();
    CHECK_EQUAL(timesSetUpAgain, 0);
    CHECK(!rider_stats::raceHasBrokenStats());

    registers.esp = kStack + 0x400;
    retricky_rider_put_at_start();
    rider_stats::applyEachFrame();
    rider_stats::applyEachFrame();
    CHECK_EQUAL(timesSetUpAgain, 1);
    CHECK_EQUAL(registers.esp, kStack + 0x400);
    CHECK(rider_stats::raceHasBrokenStats());
    CHECK_EQUAL(memory.read8(kOneStat), 100);
    CHECK_EQUAL(memory.read8(kJustBeforeStats), 7); // Only the stats change.
    CHECK_EQUAL(memory.read8(kJustAfterStats), 7);
    CHECK_EQUAL(memory.read32(kHighestStats), kHighest);

    rider_stats::setBrokenStats(0);
    rider_stats::applyEachFrame();
    CHECK(rider_stats::raceHasBrokenStats());
    retricky_rider_put_at_start();
    rider_stats::applyEachFrame();
    CHECK(!rider_stats::raceHasBrokenStats());
    CHECK_EQUAL(memory.read8(kOneStat), 85);
    memory.write32(0x001E3C7C, 0);
}

// What the game writes the number beside a bar with.
std::string numberText() {
    std::string text;
    for (std::uint32_t address = 0x0019871C; gameMemory->read8(address) != 0; ++address) {
        text += static_cast<char>(gameMemory->read8(address));
    }
    return text;
}

// More than a byte holds, so it is added as the game reads the stat.
void brokenStatsGoPast50Points() {
    startAgain();
    constexpr std::uint32_t kRacer = kPlayers + 0x29B0;
    constexpr std::uint32_t kRival = kRacer + 0x98;
    constexpr std::uint32_t kSpeed = 0x0E;
    constexpr std::uint32_t kGrip = 0x13;
    constexpr std::uint32_t kOther = 0x0F; // A stat that is not on the bars.
    for (const std::uint32_t racer : {kRacer, kRival}) {
        gameMemory->write8(racer + kSpeed, 255);
        gameMemory->write8(racer + kGrip, 255);
        gameMemory->write8(racer + kOther, 191);
    }

    gameMemory->write8(kRacer + 0x7D, 0);
    gameMemory->write8(kRival + 0x7D, 0xFF);

    // The game's objects for the two riders, one after the other.
    gameMemory->write32(kSaved + 0x494, kRacer);
    gameMemory->write32(kSaved + 4 + 0x494, kRival);

    rider_stats::setFullStats(true);
    rider_stats::setBrokenStats(200);
    rider_stats::applyEachFrame();
    checkBars(41, 41, 9, 50); // Any longer runs off the panel.
    CHECK_EQUAL(numberText(), std::string("200/200"));
    rider_stats::applyEachFrame();
    CHECK_EQUAL(numberText(), std::string("%d/%d"));
    CHECK_EQUAL(retricky_rider_stat(kRacer + kSpeed, 400), 255u); // From the next race.
    CHECK_EQUAL(retricky_rider_speed(kSaved, 100.0f), 100.0f);
    setUpRider(kForPlayer);
    CHECK_EQUAL(gameMemory->read32(kHighestStats), kAll100);
    setUpRider(kForRival);
    CHECK_EQUAL(retricky_rider_stat(kRacer + kSpeed, 400), 1020u);
    CHECK_EQUAL(retricky_rider_stat(kRacer + kSpeed, 200), 510u);
    CHECK_EQUAL(retricky_rider_stat(kRacer + kGrip, 400), 2550u);
    CHECK_EQUAL(retricky_rider_stat(kRacer + kOther, 400), 191u);
    CHECK_EQUAL(retricky_rider_stat(kRival + kSpeed, 400), 255u);
    CHECK_EQUAL(retricky_rider_speed(kSaved, 100.0f), 250.0f);
    CHECK_EQUAL(retricky_rider_speed(kSaved + 4, 100.0f), 100.0f);

    rider_stats::setBrokenStats(500);
    checkBars(41, 41, 9, 50);
    CHECK_EQUAL(numberText(), std::string("500/500"));
    setUpRider(kForPlayer);
    CHECK_EQUAL(retricky_rider_stat(kRacer + kSpeed, 1000), 2550u);
    CHECK_EQUAL(retricky_rider_stat(kRacer + kSpeed, 400), 1020u);
    CHECK_EQUAL(retricky_rider_speed(kSaved, 100.0f), 350.0f);

    rider_stats::setBrokenStats(50);
    setUpRider(kForPlayer);
    CHECK_EQUAL(retricky_rider_stat(kRacer + kSpeed, 400), 255u);
    CHECK_EQUAL(retricky_rider_speed(kSaved, 100.0f), 100.0f);
    rider_stats::setBrokenStats(100);
    setUpRider(kForPlayer);
    CHECK_EQUAL(retricky_rider_stat(kRacer + kSpeed, 400), 510u);
    CHECK_EQUAL(retricky_rider_speed(kSaved, 100.0f), 150.0f);
    rider_stats::setFullStats(false);
    setUpRider(kForPlayer);
    CHECK_EQUAL(retricky_rider_stat(kRacer + kSpeed, 400), 255u);
}

void rivalsRideAsUsual() {
    startAgain();
    rider_stats::setFullStats(true);
    rider_stats::setBrokenStats(100);
    rider_stats::applyEachFrame();
    timesStatsScreenFilled = 0;
    setUpRider(kForPlayer);
    setUpRider(kForRival);
    CHECK_EQUAL(gameMemory->read8(kMaxAttributes), 0);
    CHECK_EQUAL(gameMemory->read32(kHighestStats), kHighest);
    setUpRider(kForPlayer); // A second player.
    CHECK_EQUAL(gameMemory->read8(kMaxAttributes), 1);
    rider_stats::applyEachFrame();
    CHECK_EQUAL(gameMemory->read8(kMaxAttributes), 1);
    CHECK_EQUAL(timesStatsScreenFilled, 1); // It was off for a moment.
}

void nothingIsFilledInBeforeThereArePlayers() {
    startAgain();
    gameMemory->write32(kSlot + 0x18, 0);
    rider_stats::setFullStats(true);
    rider_stats::applyEachFrame();
    CHECK_EQUAL(timesStatsScreenFilled, 0);
}

int main() {
    GuestMemory memory;
    memory.commit(0x00190000, 0x70000); // The game's own values.
    memory.commit(kStack, 0x5000);
    gameMemory = &memory;
    RUN_TEST(theAveragesAreTheGames);
    RUN_TEST(withTheCheatsOffNothingChanges);
    RUN_TEST(fullStatsAreTheRidersOwnHighest);
    RUN_TEST(brokenStatsUpTo50Points);
    RUN_TEST(brokenStatsGoPast50Points);
    RUN_TEST(aChangeCountsAfterARestart);
    RUN_TEST(rivalsRideAsUsual);
    RUN_TEST(nothingIsFilledInBeforeThereArePlayers);
    return simple_test::finish();
}
