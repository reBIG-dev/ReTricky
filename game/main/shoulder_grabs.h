// The PS2 version's buttons for grabbing, boosting and late tricks, on every
// controller.
//
// Every rider has 15 grabs, in the Xbox version too: one for each way to hold
// L1, L2, R1 and R2. The original Xbox controller had no L1 and R1, so there
// the game only listens for seven of them, with the triggers and Y. This gives it
// the PS2's buttons for all 15, where L1 and R1 are the Xbox's White and Black.
//
// Black was the modifier for late tricks. That moves to Triangle (Y), which does
// nothing while riding in the PS2 version. Boosting and tweaking is only on
// Square (X), as there; the Xbox version had it on B as well. The game's button
// prompts follow. See docs/game/grabs.md.

#pragma once

namespace shoulder_grabs {

// Frees Triangle for something else: late tricks are then on the D-pad only, and
// the second set of controls has no button for the view from the rider's eyes. Can be
// changed at any time.
void setModifierIsFree(bool free);

// Called once a frame by the game's thread.
void applyEachFrame();

} // namespace shoulder_grabs
