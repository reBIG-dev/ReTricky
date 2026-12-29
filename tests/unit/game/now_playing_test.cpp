#include "now_playing.h"

#include "retricky/core/guest_memory.h"
#include "retricky/ipc/now_playing.h"
#include "retricky/kernel/kernel.h"

#include "simple_test.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <thread>

using retricky::core::GuestMemory;
using retricky::ipc::NowPlaying;

// The game's memory is a stand-in here.
namespace {
GuestMemory* gameMemory = nullptr;

constexpr std::uint32_t kGame = 0x00300000;
constexpr std::uint32_t kRace = 0x00301000;
constexpr std::uint32_t kRiders = 0x00302000;
constexpr std::uint32_t kReplay = 0x00303000;
constexpr std::uint32_t kMenus = 0x00304000;
constexpr std::uint32_t kMenu = 0x00305000;
constexpr std::uint32_t kFirstRider = 0x00308000;
constexpr std::uint32_t kSecondRider = 0x00310000;
constexpr std::uint32_t kRacers = 0x001DE900;
constexpr std::uint32_t kRacerSize = 0x98;

constexpr std::uint32_t kGaribaldi = 0;
constexpr std::uint32_t kAlaska = 11;
constexpr std::uint32_t kShowoff = 3;
constexpr std::uint32_t kCircuitRace = 4;
constexpr std::uint32_t kLesson = 6;
constexpr std::uint32_t kMoby = 4;
constexpr std::uint32_t kZoe = 5;
constexpr std::uint8_t kRival = 0xFF;

const std::filesystem::path kFolder =
    std::filesystem::temp_directory_path() / "retricky-game-now-playing-test";
} // namespace

GuestMemory* retricky::kernel::installedMemory() {
    return gameMemory;
}

namespace {

// A race of two riders. The second one has a player.
void startRace(std::uint32_t course, std::uint32_t event) {
    GuestMemory& memory = *gameMemory;
    memory.write32(0x001E3C7C, kGame);
    memory.write32(kGame + 0x72C, kRace);
    memory.write32(0x001DEC90, course);
    memory.write32(0x001DEC94, event);
    memory.write32(kRace + 0x1C, kRiders);
    memory.write32(kRace + 0x40, kReplay);
    memory.write32(kReplay + 0x20, 0);
    memory.write32(0x001DE8FC, 2);

    memory.write8(kRacers + 0x7D, kRival);
    memory.write32(kRacers + 0x50, kZoe);
    memory.write8(kRacers + kRacerSize + 0x7D, 0);
    memory.write32(kRacers + kRacerSize + 0x50, kMoby);
    memory.write32(kRiders + 0xC4, kFirstRider);
    memory.write32(kRiders + 0xC8, kSecondRider);
    memory.write32(kFirstRider + 0x494, kRacers);
    memory.write32(kSecondRider + 0x494, kRacers + kRacerSize);
}

void leaveRace() {
    gameMemory->write32(kGame + 0x72C, 0);
}

// The open menu, by its table of functions.
void openMenu(std::uint32_t table) {
    leaveRace();
    gameMemory->write32(kGame + 0x730, kMenus);
    gameMemory->write32(kMenus + 0xBC, kMenu);
    gameMemory->write32(kMenu, table);
    gameMemory->write32(kMenu + 8, kMenus + 0xA4);
}

// The list then starts with its own end.
void closeAllMenus() {
    gameMemory->write32(kMenus + 0xBC, kMenus + 0xA4);
    gameMemory->write32(kMenus + 0xA4 + 8, kMenus + 0xA4);
}

// Whether the launcher gets to read this after the next frame. The file is written on
// another thread.
bool tells(const std::optional<NowPlaying>& expected) {
    now_playing::applyEachFrame();
    const auto path = retricky::ipc::nowPlayingPath(kFolder);
    for (int i = 0; i < 300; ++i) {
        if (retricky::ipc::readNowPlaying(path) == expected) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

} // namespace

void offTellsNothing() {
    now_playing::setOn(false);
    startRace(kGaribaldi, kShowoff);
    CHECK(tells(std::nullopt));
}

void aRaceAndTheMenus() {
    now_playing::setOn(true);
    startRace(kGaribaldi, kShowoff);
    CHECK(tells(NowPlaying{"Showoff, Garibaldi", "Moby (Single Player)", "Garibaldi", "Moby"}));
    leaveRace(); // The course and the event keep their numbers.
    CHECK(tells(NowPlaying{"In the menus", ""}));
    startRace(kAlaska, kCircuitRace);
    CHECK(
        tells(NowPlaying{"World Circuit Race, Alaska", "Moby (Single Player)", "Alaska", "Moby"}));
}

void characterSelect() {
    openMenu(0x001985D0);
    CHECK(tells(NowPlaying{"Character Select", ""}));
    openMenu(0x00198438); // Select Venue.
    CHECK(tells(NowPlaying{"In the menus", ""}));
    openMenu(0x00198358); // Outfits.
    CHECK(tells(NowPlaying{"Character Select", ""}));
    closeAllMenus();
    CHECK(tells(NowPlaying{"In the menus", ""}));
}

void twoPlayers() {
    startRace(kGaribaldi, kShowoff);
    gameMemory->write8(kRacers + 0x7D, 1);
    CHECK(
        tells(NowPlaying{"Showoff, Garibaldi", "Zoe and Moby (Two Players)", "Garibaldi", "Zoe"}));
}

void aReplay() {
    startRace(kGaribaldi, kShowoff);
    gameMemory->write32(kReplay + 0x20, 1);
    CHECK(tells(NowPlaying{"Replay, Garibaldi", "Moby (Single Player)", "Garibaldi", "Moby"}));
    gameMemory->write32(kReplay + 0x20, 10);
    CHECK(tells(NowPlaying{"Showoff, Garibaldi", "Moby (Single Player)", "Garibaldi", "Moby"}));
}

void theLessons() {
    startRace(10, kLesson);
    gameMemory->write32(kRace + 0x40, 0); // They have no replay.
    CHECK(tells(NowPlaying{"Trick Tutorial", "Moby (Single Player)", "", "Moby"}));
}

void numbersTheGameDoesNotHave() {
    startRace(1000, 1000);
    gameMemory->write32(kRacers + kRacerSize + 0x50, 1000);
    CHECK(tells(NowPlaying{"Riding", "Single Player"}));
}

void nothingChangesWhileARaceIsSetUp() {
    leaveRace();
    CHECK(tells(NowPlaying{"In the menus", ""}));
    startRace(kGaribaldi, kShowoff);
    gameMemory->write32(kRiders + 0xC8, 0); // The player's rider is not there yet.
    CHECK(tells(NowPlaying{"In the menus", ""}));
}

void switchedOffTheFileGoes() {
    now_playing::setOn(false);
    CHECK(tells(std::nullopt));
    now_playing::setOn(true);
    startRace(kGaribaldi, kShowoff);
    CHECK(tells(NowPlaying{"Showoff, Garibaldi", "Moby (Single Player)", "Garibaldi", "Moby"}));
}

int main() {
    GuestMemory memory;
    memory.commit(0x001D0000, 0x30000); // The game's own values.
    memory.commit(kGame, 0x20000);
    gameMemory = &memory;
    std::filesystem::remove_all(kFolder);
    now_playing::setFolder(kFolder);

    RUN_TEST(offTellsNothing);
    RUN_TEST(aRaceAndTheMenus);
    RUN_TEST(characterSelect);
    RUN_TEST(twoPlayers);
    RUN_TEST(aReplay);
    RUN_TEST(theLessons);
    RUN_TEST(numbersTheGameDoesNotHave);
    RUN_TEST(nothingChangesWhileARaceIsSetUp);
    RUN_TEST(switchedOffTheFileGoes);
    std::filesystem::remove_all(kFolder);
    return simple_test::finish();
}
