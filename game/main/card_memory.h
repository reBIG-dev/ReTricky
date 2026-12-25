// The graphics card's own memory, which ReTricky shares with every other
// program. When it runs short, Windows moves things to the PC's memory, which
// the card reads many times slower: with the game's picture there, a card that
// could draw hundreds of frames a second manages twenty.
#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace game_window {

class CardMemory {
  public:
    // For the card SDL draws with, by its name. Null where the system has no
    // such numbers (anything but Windows).
    static std::unique_ptr<CardMemory> forCard(const char* cardName);

    virtual ~CardMemory() = default;

    // Tells the system how much of the card's memory the game cannot do
    // without. Returns how much it granted, in bytes.
    virtual std::uint64_t reserve(std::uint64_t bytes) = 0;

    // For the log: what the game uses now, and how much it may.
    virtual std::string describe() const = 0;
};

} // namespace game_window
