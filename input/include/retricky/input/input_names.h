// Keys and controller buttons: their names in the settings file, and the texts
// the player sees for them.
//
// The two are kept apart on purpose. The settings file and the game only use
// the names, which never change; what is shown for a name comes from
// inputLabel alone, so that is the one place to change to show, for example,
// the button pictures of the player's own controller.
#pragma once

#include "retricky/settings/controls.h"

#include <SDL3/SDL.h>

#include <optional>
#include <string>

namespace retricky::input {

// ---- Keys ----
// Named by SDL after their place on a US keyboard, such as "Left Shift", so a
// binding is in the same place on any layout.

// "" for a key SDL has no name for.
std::string keyName(SDL_Scancode key);

// Nothing if there is no such key.
std::optional<SDL_Scancode> keyFromName(const std::string& name);

// ---- Controller buttons, triggers and sticks ----
// Buttons and triggers have SDL's names, such as "a", "leftshoulder" and
// "righttrigger". A stick is pushed one way: "-leftx" is the left stick to the
// left, "+lefty" the left stick down.

struct PadInput {
    // A button, or SDL_GAMEPAD_BUTTON_INVALID for a trigger or stick.
    SDL_GamepadButton button = SDL_GAMEPAD_BUTTON_INVALID;
    SDL_GamepadAxis axis = SDL_GAMEPAD_AXIS_INVALID;
    int direction = 1; // For a stick: 1 right or down, -1 left or up.

    bool isButton() const {
        return button != SDL_GAMEPAD_BUTTON_INVALID;
    }
    bool isTrigger() const {
        return axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
    }
    bool isStick() const {
        return !isButton() && !isTrigger();
    }
};

std::string padInputName(const PadInput& input);

// Nothing if there is no such button, trigger or stick.
std::optional<PadInput> padInputFromName(const std::string& name);

// ---- For the screens ----

// The text for an input of a device, such as "Left Shift" or "Left Bumper
// (L1)". Keys are shown as on the player's own keyboard layout. "-" for none,
// and a name that means nothing is shown as it is.
std::string inputLabel(settings::Device device, const std::string& name);

// The same for a controller's button, by the name it has on the controller of
// a profile: "a" is Cross for "ps2".
std::string buttonLabel(const std::string& profile, const std::string& name);

} // namespace retricky::input
