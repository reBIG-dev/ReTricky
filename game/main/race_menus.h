// The menus the game shows over a race: pause, the tips before it, the results.

#pragma once

#include <cstdint>

namespace race_menus {

// Whether there is a race, the trick tutorial included. Outside one, the player is
// in the game's other menus. Call on the game's thread.
bool isRaceRunning();

} // namespace race_menus

extern "C" {
// In the PS2 version the pause menu says "back" at the bottom right, with the button
// that goes back to the race. The Xbox's has neither the text nor the button. These two
// add them. lifted_code_bridge.c calls them with the address of the menu.
//
// Called after the game has drawn the menu: adds the text.
void retricky_pause_menu_drawn(std::uint32_t menu);
// Called before the menu looks at what is pressed. If it is the button to go back, closes
// the menu and returns 1; the menu must not look then.
int retricky_pause_menu_left(std::uint32_t menu);
}
