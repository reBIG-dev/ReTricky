// See now_playing.h.

#include "now_playing.h"

#include "background_worker.h"
#include "game_call.h"
#include "race_riders.h"

#include "retricky/core/log.h"
#include "retricky/ipc/now_playing.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace now_playing {
namespace {

using retricky::ipc::NowPlaying;

// The address of the game's main object, and in it that of its race object (0
// outside races).
constexpr std::uint32_t kGame = 0x001E3C7C;
constexpr std::uint32_t kGameRace = 0x72C;

// In the main object too: the address of the menus (0 outside them). They hold a list of
// the open menus. This is where it keeps the newest one, which starts with the address of
// its table of functions. That tells which menu it is.
constexpr std::uint32_t kGameMenus = 0x730;
constexpr std::uint32_t kNewestMenu = 0xBC;

// In a menu: the address of the one opened before it. The end of the list has its own.
constexpr std::uint32_t kOlderMenu = 8;

// The menus in which a player chooses a character and gets it ready.
constexpr std::array<std::uint32_t, 8> kCharacterMenus = {
    0x001985D0, // Choosing a character.
    0x00198208, // Accepting it.
    0x00198198, // Its own menu, which leads to the ones below.
    0x00198358, // Outfits.
    0x001986B0, // Boards.
    0x001982E8, // Profile.
    0x00198278, // Trick book.
    0x001984A8, // Its name.
};

// The numbers of the course and of the kind of event. In the menus they are still those
// of the last race, or half chosen.
constexpr std::uint32_t kCourse = 0x001DEC90;
constexpr std::uint32_t kEvent = 0x001DEC94;

// In the race object: the address of its replay (0 in the lessons), and in that what it
// is doing. From 1 to 9 it is being shown.
constexpr std::uint32_t kRaceReplay = 0x40;
constexpr std::uint32_t kReplayState = 0x20;
constexpr std::uint32_t kFirstShownState = 1;
constexpr std::uint32_t kLastShownState = 9;

// In what is known about a rider: which of the game's riders it is.
constexpr std::uint32_t kRacerNumber = 0x50;

// By the game's own numbers.
constexpr std::array<const char*, 12> kCourseNames = {"Garibaldi",
                                                      "Snowdream",
                                                      "Elysium Alps",
                                                      "Mesablanca",
                                                      "Merqury City",
                                                      "Aloha Ice Jam",
                                                      "Pipedream",
                                                      "Untracked",
                                                      "Tokyo Megaplex",
                                                      "Big Air Dome",
                                                      "",
                                                      "Alaska"};
constexpr std::array<const char*, 8> kEventNames = {
    "Practice",
    "Freeride",
    "Race",
    "Showoff",
    "World Circuit Race",
    "World Circuit Showoff",
    "", // The lessons, which have a course of their own.
    "Time Challenge",
};
constexpr std::uint32_t kLessons = 6;
constexpr std::array<const char*, 12> kRiderNames = {"Eddie",  "Kaori",  "Luther", "Mac",
                                                     "Moby",   "Zoe",    "JP",     "Elise",
                                                     "Psymon", "Seeiah", "Brodi",  "Marisol"};

// Empty if the game has no such number.
template <std::size_t Count>
std::string nameOf(const std::array<const char*, Count>& names, std::uint32_t number) {
    return number < Count ? names[number] : "";
}

std::filesystem::path file;
std::atomic<bool> isOn = false;

// What the launcher was told last, or nothing if it was told nothing. Used by the
// game's thread only.
std::optional<NowPlaying> told;

BackgroundWorker& writer() {
    static BackgroundWorker* only = new BackgroundWorker();
    return *only;
}

bool choosesCharacter(std::uint32_t game) {
    auto& memory = GameCall::memory();
    const std::uint32_t menus = memory.read32(game + kGameMenus);
    if (menus == 0) {
        return false;
    }
    const std::uint32_t menu = memory.read32(menus + kNewestMenu);
    if (menu == 0 || memory.read32(menu + kOlderMenu) == menu) {
        return false; // None is open.
    }
    return std::ranges::find(kCharacterMenus, memory.read32(menu)) != kCharacterMenus.end();
}

bool showsReplay(std::uint32_t race) {
    auto& memory = GameCall::memory();
    const std::uint32_t replay = memory.read32(race + kRaceReplay);
    if (replay == 0) {
        return false;
    }
    const std::uint32_t state = memory.read32(replay + kReplayState);
    return state >= kFirstShownState && state <= kLastShownState;
}

// Empty in the lessons.
std::string courseName() {
    return nameOf(kCourseNames, GameCall::memory().read32(kCourse));
}

std::string riderName(const race_riders::PlayersRider& rider) {
    return nameOf(kRiderNames, GameCall::memory().read32(rider.racer + kRacerNumber));
}

// Such as "Showoff, Garibaldi".
std::string describeRace(std::uint32_t race) {
    const std::uint32_t event = GameCall::memory().read32(kEvent);
    if (event == kLessons) {
        return "Trick Tutorial";
    }

    std::string doing = showsReplay(race) ? "Replay" : nameOf(kEventNames, event);
    if (doing.empty()) {
        doing = "Riding";
    }
    const std::string course = courseName();
    return course.empty() ? doing : doing + ", " + course;
}

// Such as "Moby (Single Player)", or "Moby and Zoe (Two Players)" in split screen.
std::string describePlayers(const std::vector<race_riders::PlayersRider>& riders) {
    std::string names;
    for (const race_riders::PlayersRider& rider : riders) {
        const std::string name = riderName(rider);
        if (!name.empty()) {
            names += (names.empty() ? "" : " and ") + name;
        }
    }
    const std::string players = riders.size() == 1 ? "Single Player" : "Two Players";
    return names.empty() ? players : names + " (" + players + ")";
}

// Nothing while the game still sets up a race.
std::optional<NowPlaying> look() {
    auto& memory = GameCall::memory();
    const std::uint32_t game = memory.read32(kGame);
    const std::uint32_t race = game != 0 ? memory.read32(game + kGameRace) : 0;
    if (race == 0) {
        const bool choosing = game != 0 && choosesCharacter(game);
        return NowPlaying{choosing ? "Character Select" : "In the menus", ""};
    }

    const std::vector<race_riders::PlayersRider> riders = race_riders::ofPlayers();
    if (riders.empty()) {
        return std::nullopt;
    }
    return NowPlaying{describeRace(race), describePlayers(riders), courseName(),
                      riderName(riders.front())};
}

} // namespace

void setFolder(const std::filesystem::path& userData) {
    file = retricky::ipc::nowPlayingPath(userData);
}

void setOn(bool on) {
    isOn = on;
}

void applyEachFrame() {
    if (!isOn) {
        if (told) {
            told.reset();
            writer().add([] { retricky::ipc::removeNowPlaying(file); });
        }
        return;
    }

    std::optional<NowPlaying> playing = look();
    if (!playing || playing == told) {
        return;
    }
    told = std::move(playing);
    writer().add([now = *told] {
        if (!retricky::ipc::writeNowPlaying(now, file)) {
            retricky::core::logWarning("discord", "Could not write " + file.string());
        }
    });
}

} // namespace now_playing
