// No numbers about the card's memory on this system: see card_memory.h.

#include "card_memory.h"

namespace game_window {

std::unique_ptr<CardMemory> CardMemory::forCard(const char* /*cardName*/) {
    return nullptr;
}

} // namespace game_window
