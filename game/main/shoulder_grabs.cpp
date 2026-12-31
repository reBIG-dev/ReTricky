// See shoulder_grabs.h, and docs/game/grabs.md for what was found in the game.

#include "shoulder_grabs.h"

#include "game_call.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

namespace shoulder_grabs {
namespace {

// ---- The game's memory ----

// The address of the game's main object, in it that of its race object (0
// outside races), and in that those of the riders' list and, in the tutorial,
// of the lessons.
constexpr std::uint32_t kGame = 0x001E3C7C;
constexpr std::uint32_t kGameRace = 0x72C;
constexpr std::uint32_t kRaceRiders = 0x1C;
constexpr std::uint32_t kRaceLessons = 0x34;

// In the list: how many riders have a player, their addresses, and those of the
// buttons their players steer with.
constexpr std::uint32_t kPlayerCount = 0x7C;
constexpr std::uint32_t kFirstPlayer = 0x8C;
constexpr std::uint32_t kFirstButtons = 0x6C;
constexpr std::uint32_t kMostPlayers = 4;

// In such a rider: the address of what is known about who is riding.
constexpr std::uint32_t kRacerOfPlayer = 0xD24;

// The buttons, for each thing a rider can do (a grab by its number, others from
// kFirstOther): those that must be pressed, and all that are looked at. A grab
// needs exactly the first, anything else at least one of them. Then those the
// lessons show for it.
constexpr std::uint32_t kPressed = 0x8;
constexpr std::uint32_t kLookedAt = 0xAC;
constexpr std::uint32_t kShown = 0x1D0;
constexpr std::uint32_t kFirstOther = 0x1B;
constexpr std::uint32_t kActions = 0x29;

// Of those others, the ones the X and B buttons do.
constexpr std::uint32_t kBoost = 0x1D;
constexpr std::uint32_t kTweak = 0x20;

// The lessons keep the player's buttons here while a demonstration has its own.
// The first address of the object says what it is.
constexpr std::uint32_t kLessonsType = 0x00189E10;
constexpr std::uint32_t kLessonsPressed = 0xC8;
constexpr std::uint32_t kLessonsLookedAt = 0x16C;

// What the lessons are doing, and the address of the demonstration's recording:
// how many pictures of 1/60 s it has, and for each the buttons held before and
// now, as they were on the Xbox.
constexpr std::uint32_t kLessonsStep = 0xC;
constexpr std::uint32_t kDemonstrating = 5;
constexpr std::uint32_t kLessonsRecording = 0x458;
constexpr std::uint32_t kRecordingCount = 0x4;
constexpr std::uint32_t kHeldBefore = 0x24;
constexpr std::uint32_t kHeldNow = 0x28;
constexpr std::uint32_t kPictureSize = 0x2C;
constexpr std::uint32_t kMostPictures = 7200;

// Which grab of a rider each of the 15 button combinations is: a table of them
// for every rider and style. In what is known about a rider: the numbers that
// make up the row, and the rider's number. The lessons take the style the
// rider starts with, which is in a list of riders.
constexpr std::uint32_t kGrabRows = 0x001B65E0;
constexpr std::uint32_t kGrabRowSize = 0xF0;
constexpr std::uint32_t kGrabSize = 0x10;
constexpr std::uint32_t kGrabRowCount = 36;
constexpr std::uint32_t kRacerGrabs = 0x74;
constexpr std::uint32_t kRacerStyle = 0x5C;
constexpr std::uint32_t kRacerNumber = 0x50;
constexpr std::uint32_t kRiderStyles = 0x001B5698;
constexpr std::uint32_t kRiderSize = 0xF0;

// The game's texts: a table of where each one is, counted from kTextsStart. The
// controller in the menus has "tweak/boost" twice, for B (this one) and X.
constexpr std::uint32_t kGameTexts = 0x50;
constexpr std::uint32_t kTextsStart = 0x14;
constexpr std::uint32_t kTextTable = 0x24;
constexpr std::uint32_t kTextsMark = 0x4C434F4C; // "LOCL", at kTextsStart.
constexpr std::uint32_t kTweakBoostOnB = 3219;

// ---- The buttons, as the game numbers them ----

constexpr std::uint32_t kNone = 0xFFFFFFFF;
constexpr std::uint32_t kX = 0x10;
constexpr std::uint32_t kY = 0x20;
constexpr std::uint32_t kB = 0x40;
constexpr std::uint32_t kLeftTrigger = 0x200;
constexpr std::uint32_t kRightTrigger = 0x400;
constexpr std::uint32_t kBlack = 0x2000000;
constexpr std::uint32_t kWhite = 0x4000000;
constexpr std::uint32_t kNoButton = 0x40000000; // No controller has this one.

constexpr std::uint32_t kL1 = kWhite;
constexpr std::uint32_t kL2 = kLeftTrigger;
constexpr std::uint32_t kR1 = kBlack;
constexpr std::uint32_t kR2 = kRightTrigger;

constexpr std::size_t kGrabs = 15;
using Grabs = std::array<std::uint32_t, kGrabs>;

// Both are in the order of the game's btnmap0.dat, from easyA to hardE.
constexpr Grabs kXboxGrabs = {kL2,      kY,    kR2,   kL2 | kR2, kY | kR2,
                              kY | kL2, kNone, kNone, kNone,     kNone,
                              kNone,    kNone, kNone, kNone,     kY | kL2 | kR2};
constexpr Grabs kPs2Grabs = {kL2,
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
                             kL1 | kL2 | kR1 | kR2};

// What the buttons do.
struct Layout {
    const Grabs* grabs;
    std::uint32_t lookedAt; // All the buttons in the grabs.
    std::uint32_t modifier; // For late tricks.
    std::uint32_t boost;    // For boosting and tweaking.
};
constexpr Layout kXboxLayout = {&kXboxGrabs, kY | kL2 | kR2, kBlack, kX | kB};
constexpr Layout kPs2Layout = {&kPs2Grabs, kL1 | kL2 | kR1 | kR2, kY, kX};

// ---- Changing them ----

// The numbers of a rider's grabs, in the order of the combinations.
using GrabNumbers = std::array<std::uint32_t, kGrabs>;

GrabNumbers grabNumbers(std::uint32_t row) {
    GrabNumbers numbers{};
    for (std::uint32_t i = 0; i < kGrabs; ++i) {
        numbers[i] = GameCall::memory().read32(kGrabRows + row * kGrabRowSize + i * kGrabSize);
    }
    return numbers;
}

bool hasXboxLayout(std::uint32_t pressed, const GrabNumbers& numbers) {
    auto& memory = GameCall::memory();
    for (std::size_t i = 0; i < kGrabs; ++i) {
        if (memory.read32(pressed + 4 * numbers[i]) != (*kXboxLayout.grabs)[i]) {
            return false;
        }
    }
    // Which action the modifier has depends on the controls chosen in the menus.
    bool hasModifier = false;
    for (std::uint32_t action = kFirstOther; action < kActions; ++action) {
        hasModifier |= memory.read32(pressed + 4 * action) == kXboxLayout.modifier;
    }
    return hasModifier && memory.read32(pressed + 4 * kBoost) == kXboxLayout.boost;
}

// Gives a list of buttons the PS2's layout. Does nothing, and returns false, if it
// does not have the Xbox's. lookedAt is 0 for the list the lessons show.
bool change(std::uint32_t pressed, std::uint32_t lookedAt, const GrabNumbers& numbers) {
    if (!hasXboxLayout(pressed, numbers)) {
        return false;
    }

    auto& memory = GameCall::memory();
    const auto set = [&](std::uint32_t action, std::uint32_t buttons, std::uint32_t others) {
        memory.write32(pressed + 4 * action, buttons);
        if (lookedAt != 0) {
            memory.write32(lookedAt + 4 * action, buttons | others);
        }
    };

    for (std::size_t i = 0; i < kGrabs; ++i) {
        set(numbers[i], (*kPs2Layout.grabs)[i], kPs2Layout.lookedAt);
    }

    for (std::uint32_t action = kFirstOther; action < kActions; ++action) {
        if (memory.read32(pressed + 4 * action) == kXboxLayout.modifier) {
            set(action, kPs2Layout.modifier, 0);
        }
    }

    set(kBoost, kPs2Layout.boost, 0);
    set(kTweak, kPs2Layout.boost, 0);
    return true;
}

// See setModifierIsFree.
std::atomic<bool> modifierIsFree = false;

// While the modifier is free, what it does is on a button that is never pressed. That
// also marks where to put it back.
void freeOrPutBackModifier(std::uint32_t buttons) {
    auto& memory = GameCall::memory();
    const bool free = modifierIsFree;
    const std::uint32_t before = free ? kPs2Layout.modifier : kNoButton;
    const std::uint32_t now = free ? kNoButton : kPs2Layout.modifier;
    for (std::uint32_t action = kFirstOther; action < kActions; ++action) {
        const std::uint32_t pressed = buttons + kPressed + 4 * action;
        if (memory.read32(pressed) == before) {
            memory.write32(pressed, now);
            memory.write32(buttons + kLookedAt + 4 * action, now);
        }
    }
}

// The buttons that do on the PS2 what the held ones do on the Xbox. The recordings
// hold no modifier.
std::uint32_t translated(std::uint32_t held) {
    std::uint32_t result = held & ~(kXboxLayout.lookedAt | kXboxLayout.boost);
    if ((held & kXboxLayout.boost) != 0) {
        result |= kPs2Layout.boost;
    }
    const auto grab = std::ranges::find(kXboxGrabs, held & kXboxLayout.lookedAt);
    if (grab != kXboxGrabs.end()) {
        result |= kPs2Grabs[static_cast<std::size_t>(grab - kXboxGrabs.begin())];
    }
    return result;
}

void translateRecording(std::uint32_t recording) {
    auto& memory = GameCall::memory();
    const std::uint32_t count = std::min(memory.read32(recording + kRecordingCount), kMostPictures);
    for (std::uint32_t i = 0; i < count; ++i) {
        for (const std::uint32_t held : {kHeldBefore, kHeldNow}) {
            const std::uint32_t at = recording + i * kPictureSize + held;
            memory.write32(at, translated(memory.read32(at)));
        }
    }
}

void changePlayer(std::uint32_t buttons, std::uint32_t racer, std::uint32_t lessons) {
    auto& memory = GameCall::memory();
    const std::uint32_t firstRow = 3 * memory.read32(racer + kRacerGrabs);
    const std::uint32_t row = firstRow + memory.read32(racer + kRacerStyle);
    const std::uint32_t lessonRow =
        firstRow + memory.read32(kRiderStyles + memory.read32(racer + kRacerNumber) * kRiderSize);
    if (row >= kGrabRowCount || lessonRow >= kGrabRowCount) {
        return;
    }

    const GrabNumbers numbers = grabNumbers(row);
    const GrabNumbers lessonNumbers = grabNumbers(lessonRow);
    if (lessons != 0 && memory.read32(lessons + kLessonsStep) == kDemonstrating) {
        // The game has just loaded the recording along with these buttons, so
        // both are still the Xbox's or both have been changed.
        if (change(buttons + kPressed, buttons + kLookedAt, lessonNumbers)) {
            translateRecording(memory.read32(lessons + kLessonsRecording));
        }
    } else {
        change(buttons + kPressed, buttons + kLookedAt, numbers);
    }

    if (lessons != 0) {
        change(lessons + kLessonsPressed, lessons + kLessonsLookedAt, numbers);
    }

    change(buttons + kShown, 0, lessonNumbers);
    freeOrPutBackModifier(buttons);
}

// With one button for boosting there is one text for it in the menus. The game
// loads its texts more than once, so this empties it each time.
void hideSecondBoostText(std::uint32_t game) {
    auto& memory = GameCall::memory();
    const std::uint32_t texts = memory.read32(game + kGameTexts);
    if (texts != 0 && memory.read32(texts + kTextsStart) == kTextsMark) {
        memory.write16(texts + kTextsStart + memory.read32(texts + kTextTable + 4 * kTweakBoostOnB),
                       0);
    }
}

} // namespace

void setModifierIsFree(bool free) {
    modifierIsFree = free;
}

void applyEachFrame() {
    auto& memory = GameCall::memory();
    const std::uint32_t game = memory.read32(kGame);
    if (game != 0) {
        hideSecondBoostText(game);
    }

    const std::uint32_t race = game != 0 ? memory.read32(game + kGameRace) : 0;
    const std::uint32_t riders = race != 0 ? memory.read32(race + kRaceRiders) : 0;
    if (riders == 0) {
        return;
    }

    std::uint32_t lessons = memory.read32(race + kRaceLessons);
    if (lessons != 0 && memory.read32(lessons) != kLessonsType) {
        lessons = 0;
    }

    // The game counts a player once the rider is complete.
    const std::uint32_t count = memory.read32(riders + kPlayerCount);
    for (std::uint32_t i = 0; i < count && i < kMostPlayers; ++i) {
        const std::uint32_t buttons = memory.read32(riders + kFirstButtons + 4 * i);
        const std::uint32_t player = memory.read32(riders + kFirstPlayer + 4 * i);
        const std::uint32_t racer = memory.read32(player + kRacerOfPlayer);
        changePlayer(buttons, racer, lessons);
    }
}

} // namespace shoulder_grabs
