// The videos the game starts with: EA BIG and SSX Tricky's intro.

#pragma once

#include <cstdint>

namespace intro_videos {

// Whether the game goes straight to the title screen when it starts. The intro still
// plays when the title screen is left alone for a while, as in the game.
void setSkipped(bool skipped);

} // namespace intro_videos

extern "C" {
// lifted_code_bridge.c calls this just before the game chooses what to show first: the
// videos, or the title screen.
void retricky_before_first_screen(void);
}
