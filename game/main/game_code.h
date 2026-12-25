// The code translated from the player's disc, and where it comes from.
//
// In a release it is a library of its own beside retricky.exe, built on the
// player's PC (see game/library/game_code_interface.h). In a developer build
// with RETRICKY_BUILD_GAME it is part of the program.
#pragma once

#include <string>

namespace game_code {

// Makes the game's code ready to run. Call before anything else that touches
// the game. Returns "" if it is ready, otherwise what is wrong, for the player.
std::string load();

} // namespace game_code
