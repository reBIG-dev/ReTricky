// Keys and controllers in the launcher. Turns SDL's keyboard and gamepad
// events into moves on the screens:
//
//   Keyboard               Controller          Move
//   arrow keys             d-pad, left stick   up, down, left, right
//   Enter, Space           A, Start            press the chosen button
//   Escape, Backspace      B, Y                back
//   Delete                 X                   no key or button (Controls tab)
//   Page Up, Page Down     left/right shoulder previous/next settings tab
//
// A d-pad or stick held in one direction repeats, like a held key.
#pragma once

#include "launcher_screens.h"

#include <SDL3/SDL.h>

#include <optional>

namespace retricky::launcher {

// Opens every controller that is not open yet, as only open ones can be read.
// Returns whether there is one.
bool openControllers();

class LauncherInput {
  public:
    LauncherInput() = default;
    ~LauncherInput();
    LauncherInput(const LauncherInput&) = delete;
    LauncherInput& operator=(const LauncherInput&) = delete;

    // Handles one event. Returns true if it was a key or controller button
    // for the screens (the window should then show the chosen button).
    bool handle(const SDL_Event& event, LauncherScreens& screens);

    // Repeats a held d-pad or stick direction. Call every frame. Returns true
    // if it moved.
    bool update(LauncherScreens& screens);

  private:
    // The direction the controllers are held in now, if any.
    std::optional<LauncherScreens::Move> heldDirection() const;

    std::optional<LauncherScreens::Move> held_;
    bool waitForRelease_ = false;
    Uint64 nextRepeat_ = 0; // In milliseconds since SDL started.
};

} // namespace retricky::launcher
