// The players' riders in the race being run, as the game keeps them.
#pragma once

#include <cstdint>
#include <vector>

namespace race_riders {

constexpr std::uint32_t kMost = 6; // Riders in a race, rivals included.

struct PlayersRider {
    std::uint32_t place = 0;  // Among all riders of the race, from 0.
    std::uint32_t racer = 0;  // The address of who it is: name, stats, player's number.
    std::uint32_t object = 0; // The address of the game's object for the rider.
    std::uint8_t player = 0;  // The player's number.
};

// None outside a race, and while the game still sets one up. Call on the game's
// thread.
std::vector<PlayersRider> ofPlayers();

// Whether a rider has not started yet. After "Restart" that can be over within a frame.
bool waitsAtTheStart(const PlayersRider& rider);

} // namespace race_riders
