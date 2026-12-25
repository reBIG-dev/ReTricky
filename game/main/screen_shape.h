// The screen's shape, as the game's renderer keeps it.
#pragma once

// Tells the game's renderer about a screen shape chosen in the settings menu.
// Called by the game's thread after each frame (see replaced_SetDisplayMode).
void keepScreenShape();

// Whether the game has black bars above and below the picture, as while it shows the
// course before a race. Also when the player has chosen not to see them.
bool hasCinematicBars();
