// See race_riders.h.

#include "race_riders.h"

#include "game_call.h"

namespace race_riders {
namespace {

// The address of the game's main object, and in it that of its race object (0
// outside races).
constexpr std::uint32_t kGame = 0x001E3C7C;
constexpr std::uint32_t kGameRace = 0x72C;

// In the race object: the address of the list of riders. In the list: the
// addresses of the objects of up to six riders.
constexpr std::uint32_t kRaceRiders = 0x1C;
constexpr std::uint32_t kFirstRider = 0xC4;

// How many riders are in the race, and who they are: for each, among others,
// the player's number (one byte, negative for a rival).
constexpr std::uint32_t kRacerCount = 0x001DE8FC;
constexpr std::uint32_t kRacers = 0x001DE900;
constexpr std::uint32_t kRacerSize = 0x98;
constexpr std::uint32_t kRacerPlayer = 0x7D;

// In a rider's object: what the rider is doing, and the address of the rider's
// place in kRacers.
constexpr std::uint32_t kRiderState = 0x458;
constexpr std::uint32_t kRacerOfRider = 0x494;

// Up to this state the rider is still waiting at the start.
constexpr std::uint32_t kWaitingAtTheStart = 1;

} // namespace

std::vector<PlayersRider> ofPlayers() {
    auto& memory = GameCall::memory();
    const std::uint32_t game = memory.read32(kGame);
    const std::uint32_t race = game != 0 ? memory.read32(game + kGameRace) : 0;
    const std::uint32_t riders = race != 0 ? memory.read32(race + kRaceRiders) : 0;
    std::vector<PlayersRider> found;

    if (riders == 0) {
        return found;
    }

    const std::uint32_t count = memory.read32(kRacerCount);
    for (std::uint32_t i = 0; i < count && i < kMost; ++i) {
        PlayersRider rider;
        rider.place = i;
        rider.racer = kRacers + i * kRacerSize;
        rider.object = memory.read32(riders + kFirstRider + 4 * i);
        rider.player = memory.read8(rider.racer + kRacerPlayer);
        const bool isRival = rider.player >= 0x80;

        // While a race is being set up its riders are not all there yet.
        if (!isRival && rider.object != 0 &&
            memory.read32(rider.object + kRacerOfRider) == rider.racer) {
            found.push_back(rider);
        }
    }

    return found;
}

bool waitsAtTheStart(const PlayersRider& rider) {
    return GameCall::memory().read32(rider.object + kRiderState) <= kWaitingAtTheStart;
}

} // namespace race_riders
