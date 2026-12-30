# The buttons in the menus

The game's menus listen for the Xbox's buttons: A selects, B goes back, X opens
options, and Y does a few other things. On the PS2, Triangle goes back. So in the
menus ReTricky gives the game other buttons than the ones pressed, by the controller
that is chosen (`menuButtons` in `settings/src/controls.cpp`):

| Controller | Selects | Goes back | Options | Goes back when swapped |
|------------|---------|-----------|---------|------------------------|
| Xbox, Xbox Alt, Xbox 360 | A | B | X | Y |
| PS2 | Cross | Triangle | Square | Circle |
| GC, GC Alt | A | B | X | Y |
| Switch | A | B | Y | Y (options go to B) |

"Swap menu back button" at the top of the Controls tab, or `game.swap_menu_back`, chooses the last
column. The button that went back then does what the other one did.

On the GameCube's controller, B is where the Xbox has X, so options are on the button
on the right, its X. On the Switch's, A is on the right and B is the lowest one, as in
Nintendo's own menus.

"Change camera button", right under it, is about the races: see docs/game/camera-presets.md.

This is for controllers only: the keys stay as they are, and so do the buttons while
riding (docs/game/grabs.md).

## How it works

`game_input.cpp` swaps the buttons while the player is in a menu: outside a race,
while a menu's panel lies over the race, or while the game shows the course between
black bars. A button that is held when it gets another meaning counts as let go of
until it is pressed again. Otherwise the Triangle that closes the pause menu would
also be pressed in the race.

The game draws the picture of the button it listens for. At the end of each frame,
`showMenuButtons` in `replaced_direct3d.cpp` has the ones that belong to a menu show
the button to press instead, from the same sheet. `button_prompts::buttonsOfMenus`
tells them from the buttons of a trick, which stay.

## "back" in the pause menu

The PS2's pause menu has "back" at the bottom right, and Triangle goes back to the
race. The Xbox version has neither. `race_menus.cpp` adds both. The game calls the two
functions of its pause menu through pointers, so `recomp_lookup_manual` in
`lifted_code_bridge.c` can step in there without a change to the translated code:

| Address | What the function does |
|---------|------------------------|
| `0x000D1760` | Draws the pause menu |
| `0x000D1C90` | Looks at what is pressed in it |
| `0x000D16A0` | Closes the menu that is open |
| `0x000D06C0` | Draws a list of texts with a button; used for "back" |
