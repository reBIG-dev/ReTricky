// See rider_stats.h, and docs/game/cheats.md for what was found in the game.
//
// Besides the cheat's byte, this replaces two small functions of the game (see
// REPLACED_FUNCTIONS in tools/lifter/lift.py): the one that works out the
// numbers on the stats bars, and one the game calls right before it works out
// a rider's stats for a race. It also answers for the places where the game
// reads those stats, and its highest speeds, while riding (see RIDER_STAT_READS
// and RIDER_SPEEDS there).

#include "rider_stats.h"

#include "game_call.h"
#include "race_riders.h"

#include "retricky/kernel/guest_registers.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace rider_stats {
namespace {

// The game's "Max attrib" byte (1 = on).
constexpr std::uint32_t kMaxAttributes = 0x001E13AB;

// Edging, Speed, Stability and Tricks, though not in that order.
constexpr std::uint32_t kStats = 4;

// The game's object for who is playing. It has a slot for each player.
constexpr std::uint32_t kPlayers = 0x001DBF50;
constexpr std::uint32_t kSlots = 4;
constexpr std::uint32_t kFirstSlot = 0x3344;
constexpr std::uint32_t kSlotSize = 0x44;
// In a slot: the player's number (one byte, negative in an empty slot), and
// the addresses of the chosen rider and of what is saved for that rider.
constexpr std::uint32_t kSlotRider = 0x14;
constexpr std::uint32_t kSlotSaved = 0x18;

// In the same object, for each slot, four numbers of 32 bits: the highest each
// stat can go, and what it was when the stats screen opened. Both are as the
// bars show them, without the board's share.
constexpr std::uint32_t kHighestStats = 0x3AC8;
constexpr std::uint32_t kStatsBefore = 0x3B08;

// In what is saved for a rider, and in the description of a board: the points
// for each stat, one byte each.
constexpr std::uint32_t kPoints = 0x10;

// The function that fills in those numbers for every slot.
constexpr std::uint32_t kFillStatsScreen = 0x00069BD0;

// In the game's table of riders, from a rider's 16 detailed stats on: the
// highest value of each of the four stats, in percent, one byte each.
constexpr std::uint32_t kDetailedStats = 16;

// Which detailed stats make up each stat: how many there are, then the place
// of each, up to three. All numbers of 32 bits.
constexpr std::uint32_t kStatParts = 0x001B87A8;
constexpr std::uint32_t kStatPartsSize = 16;

// Where the game carries on after it asked for a rider's four stats while
// setting up a race: for a player's rider, and for a rival.
constexpr std::uint32_t kSettingUpPlayer = 0x00072E31;
constexpr std::uint32_t kSettingUpRival = 0x000730D2;

// The game's method of kPlayers that sets up a player's rider for a race. It takes the
// address of the player's slot, and where in kRacers to write the rider.
constexpr std::uint32_t kSetUpPlayer = 0x00072BD0;

constexpr std::uint32_t kFullBar = 50; // What the bars show for 100 percent.

// The text the game writes the number beside a bar with: "%d/%d", with room for
// 11 letters.
constexpr std::uint32_t kNumberText = 0x0019871C;
constexpr std::string_view kNumberTextOfTheGame = "%d/%d";

// The riders in a race, in the object for who is playing. In each: the 16
// detailed stats it rides with (one byte each), and the player's number, which
// is negative for a rival.
constexpr std::uint32_t kRacers = kPlayers + 0x29B0;
constexpr std::uint32_t kRacerSize = 0x98;
constexpr std::uint32_t kMostRacers = 6;
constexpr std::uint32_t kRacerPlayer = 0x7D;

constexpr std::uint32_t kStatAt100Percent = 255;

// In the game's object for a rider in a race: the address of the rider's place
// in kRacers.
constexpr std::uint32_t kRacerOfRider = 0x494;

// How much faster than the game allows a rider can go: at 400 percent (200
// points) and with the most broken stats there are (500 points). It rises more
// slowly between those two: at 5.5 times, riders flew out of the course.
constexpr float kFastSpeed = 2.5f;
constexpr float kFastPercent = 400.0f;
constexpr float kMostSpeed = 3.5f;
constexpr float kMostPercent = 1000.0f;

// The detailed stat for how well the board's edge grips in a turn.
constexpr std::uint32_t kGrip = 5;
constexpr std::uint32_t kRacerStats = 0x0E;
constexpr std::uint32_t kRacerStatCount = 16;

// Set before the game starts and by the settings menu, on the window's thread.
std::atomic<bool> fullStats = false;
std::atomic<int> brokenStats = 0; // In points, or 0 for off.

// The rest is only used by the game thread that holds the CPU.

// Whether the cheat's byte is on because of ReTricky, not a button code.
bool switchedOn = false;

// Whether the byte was off for a moment for the sake of a rival. The game may
// have filled in the stats screen just then.
bool wasOffForRival = false;

// Whether kNumberText is changed for the moment.
bool numberTextChanged = false;

// What a stat at 100 percent counts as in this race, in percent.
std::uint32_t racePercent = 100;

// What is chosen in the settings.
struct Chosen {
    bool full = false;
    int broken = 0; // In points, or 0 for off.

    bool operator==(const Chosen&) const = default;
};

Chosen chosenNow() {
    return {fullStats, fullStats ? brokenStats.load() : 0};
}

// What the riders of this race were set up with.
Chosen usedInRace;

// Whether the riders have been put at the start since the last frame.
bool putAtStart = false;

// The rider whose highest stats are raised for the moment: where the game
// keeps them, and what they were (address 0: nobody).
std::uint32_t raisedAddress = 0;
std::uint32_t raisedBefore = 0;

// Broken stats in percent, or 0 if they are off.
std::uint32_t brokenPercent() {
    return fullStats ? static_cast<std::uint32_t>(brokenStats.load()) * 100 / kFullBar : 0;
}

// Raises each of a rider's four highest stats to this percentage, unless it is
// higher already.
void raiseHighestStats(std::uint32_t address, std::uint32_t percent) {
    auto& memory = GameCall::memory();
    raisedAddress = address;
    raisedBefore = memory.read32(address);
    for (std::uint32_t stat = 0; stat < kStats; ++stat) {
        const std::uint32_t highest =
            std::max<std::uint32_t>(memory.read8(address + stat), percent);
        memory.write8(address + stat, static_cast<std::uint8_t>(highest));
    }
}

void writeNumberText(std::string_view text) {
    std::uint32_t address = kNumberText;
    for (const char letter : text) {
        GameCall::memory().write8(address++, static_cast<std::uint8_t>(letter));
    }
    GameCall::memory().write8(address, 0);
    numberTextChanged = text != kNumberTextOfTheGame;
}

// The game also uses these to limit the points a player earns, which are
// saved, so they never stay raised.
void putHighestStatsBack() {
    if (raisedAddress != 0) {
        GameCall::memory().write32(raisedAddress, raisedBefore);
        raisedAddress = 0;
    }
}

std::uint32_t slotAddress(std::uint32_t slot) {
    return kPlayers + kFirstSlot + slot * kSlotSize;
}

// Has the game fill in the numbers of the stats screen again. With the cheat
// on they leave no points to spend, so none are taken from the save.
void fillStatsScreenAgain() {
    auto& memory = GameCall::memory();
    for (std::uint32_t slot = 0; slot < kSlots; ++slot) {
        const std::uint32_t address = slotAddress(slot);
        const bool empty = static_cast<std::int8_t>(memory.read8(address)) < 0;
        if (!empty && (memory.read32(address + kSlotRider) == 0 ||
                       memory.read32(address + kSlotSaved) == 0)) {
            return; // The game has not set up its players yet.
        }
    }

    RetrickyRegisters before{};
    retricky_read_registers(&before);
    RetrickyRegisters registers = before;
    registers.ecx = kPlayers; // The object of a method.
    retricky_write_registers(&registers);
    retricky_call_guest_function(kFillStatsScreen, nullptr, 0);
    retricky_write_registers(&before);
}

// Called as the game sets up a rider for a race. highest: where the game reads
// the rider's highest stats right after.
void prepareRider(std::uint32_t highest, bool isRival) {
    putHighestStatsBack();

    const std::uint32_t percent = brokenPercent();
    if (!isRival) {
        racePercent = std::max(percent, 100u);
        usedInRace = chosenNow();
    }

    if (!fullStats) {
        return;
    }

    GameCall::memory().write8(kMaxAttributes, isRival ? 0 : 1);
    if (isRival) {
        wasOffForRival = true;
    } else if (percent > 0) {
        raiseHighestStats(highest, std::min(percent, 100u));
    }
}

// Has the game work out the stats of a player's rider again. It does so together with
// everything else about the rider, such as the clothes, so it gets a place of its own
// to write to, and only the stats are taken from there.
void setUpStatsAgain(const race_riders::PlayersRider& rider) {
    auto& memory = GameCall::memory();
    std::uint32_t slot = 0;
    while (slot < kSlots && memory.read8(slotAddress(slot)) != rider.player) {
        ++slot;
    }

    if (slot == kSlots) {
        return;
    }

    RetrickyRegisters before{};
    retricky_read_registers(&before);
    RetrickyRegisters registers = before;
    registers.ecx = kPlayers; // The object of a method.
    registers.esp -= kRacerSize;
    const std::uint32_t copy = registers.esp; // On the game's stack.
    retricky_write_registers(&registers);
    const std::uint32_t arguments[] = {slotAddress(slot), copy};
    retricky_call_guest_function(kSetUpPlayer, arguments, 2);
    retricky_write_registers(&before);

    for (std::uint32_t stat = 0; stat < kRacerStatCount; ++stat) {
        const std::uint32_t place = kRacerStats + stat;
        memory.write8(rider.racer + place, memory.read8(copy + place));
    }

    putHighestStatsBack();
}

// "Restart" puts the riders back at the start with the stats they have. If something
// else is chosen by then, they get that.
void useChangesAtTheStart() {
    if (std::exchange(putAtStart, false) && chosenNow() != usedInRace) {
        std::ranges::for_each(race_riders::ofPlayers(), setUpStatsAgain);
    }
}

// How many times faster than the game allows a player's rider can go.
float speedIncrease() {
    const float percent = static_cast<float>(racePercent);
    if (percent <= kFastPercent) {
        return std::lerp(1.0f, kFastSpeed, (percent - 100.0f) / (kFastPercent - 100.0f));
    }
    return std::lerp(kFastSpeed, kMostSpeed,
                     (percent - kFastPercent) / (kMostPercent - kFastPercent));
}

// Whether a detailed stat in the game's memory is that of a player's rider in
// a race, not a rival's.
bool isPlayersStat(std::uint32_t address) {
    if (address < kRacers || address >= kRacers + kMostRacers * kRacerSize) {
        return false;
    }
    const std::uint32_t racer = address - (address - kRacers) % kRacerSize;
    return static_cast<std::int8_t>(GameCall::memory().read8(racer + kRacerPlayer)) >= 0;
}

} // namespace

void setFullStats(bool on) {
    fullStats = on;
}

void setBrokenStats(int points) {
    brokenStats = points;
}

bool raceHasBrokenStats() {
    return usedInRace.broken > 0;
}

void applyEachFrame() {
    auto& memory = GameCall::memory();
    putHighestStatsBack();
    if (numberTextChanged) {
        writeNumberText(kNumberTextOfTheGame);
    }

    if (fullStats) {
        const bool wasOff = memory.read8(kMaxAttributes) == 0;
        memory.write8(kMaxAttributes, 1);
        if (wasOff || wasOffForRival) {
            fillStatsScreenAgain();
        }

        switchedOn = true;
    } else if (switchedOn) {
        memory.write8(kMaxAttributes, 0);
        fillStatsScreenAgain();
        switchedOn = false;
    }

    wasOffForRival = false;
    useChangesAtTheStart();
}

} // namespace rider_stats

extern "C" {

void retricky_rider_put_at_start(void) {
    rider_stats::putAtStart = true;
}

// sub_00072880(four stats out, 16 detailed stats): each of a rider's four
// stats is the average of the detailed stats it is made of.
void replaced_AverageStats(void) {
    using namespace rider_stats;
    GameCall call;

    auto& memory = GameCall::memory();
    const std::uint32_t out = call.argument(0);
    const std::uint32_t detailed = call.argument(1);
    for (std::uint32_t stat = 0; stat < kStats; ++stat) {
        const std::uint32_t parts = kStatParts + stat * kStatPartsSize;
        const std::uint32_t count = memory.read32(parts);
        std::uint32_t sum = 0;
        for (std::uint32_t part = 0; part < count; ++part) {
            sum += memory.read8(detailed + memory.read32(parts + 4 + 4 * part));
        }

        memory.write8(out + stat, static_cast<std::uint8_t>(sum / count));
    }

    const std::uint32_t caller = call.returnAddress();
    if (caller == kSettingUpPlayer || caller == kSettingUpRival) {
        prepareRider(detailed + kDetailedStats, caller == kSettingUpRival);
    }
    call.finish(2);
}

// sub_0006AC70(slot, board, numbers out), a method of kPlayers: the numbers
// on the stats bars of a player's rider with a board. Four for each stat: the
// rider's own part when the screen opened, that part now, the board's part,
// and the highest the two can be together.
void replaced_StatsForBars(void) {
    using namespace rider_stats;
    GameCall call;
    auto& memory = GameCall::memory();
    const std::uint32_t players = call.ecx();
    const std::uint32_t slot = call.argument(0);
    const std::uint32_t board = call.argument(1);
    const std::uint32_t out = call.argument(2);
    const std::uint32_t saved = memory.read32(slot + kSlotSaved);

    std::uint32_t place = 0;
    while (place + 1 < kSlots &&
           memory.read8(players + kFirstSlot + place * kSlotSize) != memory.read8(slot)) {
        ++place;
    }

    const bool full = memory.read8(kMaxAttributes) != 0;
    const std::uint32_t percent = brokenPercent();
    const std::uint32_t points = kFullBar * percent / 100;
    if (points > kFullBar) {
        // A longer bar would run off its panel, so it stays at 50 and only the
        // number beside it goes on. The game writes that right after this, and
        // it is the same for all four stats.
        const std::string number = std::to_string(points);
        writeNumberText(number + "/" + number);
    }

    for (std::uint32_t stat = 0; stat < kStats; ++stat) {
        const std::uint32_t number = 4 * (place * kStats + stat);
        const std::uint32_t fromBoard = memory.read8(board + kPoints + stat) / 10u;
        std::uint32_t highest = memory.read32(players + kHighestStats + number);
        std::uint32_t before = memory.read32(players + kStatsBefore + number);
        std::uint32_t now = memory.read8(saved + kPoints + stat);

        if (percent > 0) {
            highest = std::max(highest + fromBoard, std::min(points, kFullBar)) - fromBoard;
            before = highest;
        }

        if (full || percent > 0) {
            now = highest;
        }

        const std::uint32_t numbers = out + stat * 16;
        memory.write32(numbers, before);
        memory.write32(numbers + 4, now);
        memory.write32(numbers + 8, fromBoard);
        memory.write32(numbers + 12, highest + fromBoard);
    }

    call.finish(3);
}

// Called in place of the game's reads of a detailed stat while it works out how
// a rider rides (RIDER_STAT_READS in lift.py). The game multiplies the answer by
// 1/255 and takes that share of the way from a formula's lowest value to its
// highest, so more than 255 goes on past the highest. most: the highest
// percentage that still helps the rider in this formula.
std::uint32_t retricky_rider_stat(std::uint32_t address, std::uint32_t most) {
    using namespace rider_stats;

    const std::uint32_t stat = GameCall::memory().read8(address);
    if (stat < kStatAt100Percent || racePercent == 100 || !isPlayersStat(address)) {
        return stat;
    }

    const std::uint32_t raised = kStatAt100Percent * std::min(racePercent, most) / 100;
    if ((address - kRacers) % kRacerSize == kRacerStats + kGrip) {
        // The faster a rider goes, the more grip the same turn takes.
        return static_cast<std::uint32_t>(static_cast<float>(raised) * speedIncrease());
    }

    return raised;
}

// Called in place of the game's reads of the speeds it holds a rider to
// (RIDER_SPEEDS in lift.py). rider: the game's object for the rider.
float retricky_rider_speed(std::uint32_t rider, float speed) {
    using namespace rider_stats;
    if (racePercent == 100 || !isPlayersStat(GameCall::memory().read32(rider + kRacerOfRider))) {
        return speed;
    }
    return speed * speedIncrease();
}

} // extern "C"
