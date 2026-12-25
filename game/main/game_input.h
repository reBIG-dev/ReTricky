// Controller input from the PC, in the shape of the Xbox's four controller
// ports.
//
// The window thread reads the PC's gamepads and keyboard through SDL3 and
// keeps one Pad per port up to date. The game's replaced controller functions
// (replaced_functions.cpp) read the pads from the game's threads.
//
// Port 1 is always plugged in, so the game can be played with the keyboard
// alone; the first gamepad also drives port 1, and further gamepads use ports
// 2 to 4.
#pragma once

#include "retricky/settings/controls.h"

#include <SDL3/SDL_events.h>

#include <array>
#include <cstdint>

namespace game_input {

constexpr std::uint32_t kPorts = 4;

// Digital buttons, as bits of Pad::buttons (the Xbox's own values).
constexpr std::uint16_t kDpadUp = 0x0001;
constexpr std::uint16_t kDpadDown = 0x0002;
constexpr std::uint16_t kDpadLeft = 0x0004;
constexpr std::uint16_t kDpadRight = 0x0008;
constexpr std::uint16_t kStart = 0x0010;
constexpr std::uint16_t kBack = 0x0020;
constexpr std::uint16_t kLeftStickClick = 0x0040;
constexpr std::uint16_t kRightStickClick = 0x0080;

// Pressure-sensitive buttons, as indexes into Pad::analogButtons (0 to 255).
enum AnalogButton {
    kA = 0,
    kB = 1,
    kX = 2,
    kY = 3,
    kBlack = 4,
    kWhite = 5,
    kLeftTrigger = 6,
    kRightTrigger = 7,
};

// One controller port, in the layout of the Xbox's XINPUT_GAMEPAD.
struct Pad {
    bool pluggedIn = false;
    std::uint16_t buttons = 0;
    std::array<std::uint8_t, 8> analogButtons{};
    // Stick positions from -32768 to 32767; up and right are positive.
    std::int16_t leftStickX = 0;
    std::int16_t leftStickY = 0;
    std::int16_t rightStickX = 0;
    std::int16_t rightStickY = 0;
};

// ---- Called by the window thread ----

// Starts listening for gamepads. Call once, after SDL_Init.
void start();

// Which key and which controller button is which of the Xbox controller's.
// Every gamepad uses the same ones. Call before the window opens; after that,
// only the window thread may.
void setBindings(const retricky::settings::Bindings& keyboard,
                 const retricky::settings::Bindings& controller);

// Which of a gamepad's face buttons does what in the menus. While riding, and for the
// keyboard, they stay as they are bound. Call it where setBindings may be called.
void setMenuButtons(const retricky::settings::MenuButtons& buttons);

// Notes gamepads being plugged in and removed.
void handleEvent(const SDL_Event& event);

// Reads every gamepad and the keyboard into the ports, and passes on rumble
// the game asked for. Call once per window frame.
void update();

// Whether the game gets the controllers and the keyboard; while it does not,
// nothing is pressed for it. When it gets them back, it first waits until
// everything has been let go of.
void setGameListens(bool listens);

// From now on port 1 is this instead of what the player presses (for the
// benchmark), and the other ports are empty.
void playWith(const Pad& pad);

// ---- Called by the game's threads ----

// A copy of one port's current state. port is 0 to kPorts - 1.
Pad readPad(std::uint32_t port);

// Those of setMenuButtons.
retricky::settings::MenuButtons menuButtons();

// Whether the player is in a menu rather than riding (see setMenuButtons). At first,
// yes. A button that is held when it gets another meaning counts as let go of until
// it is pressed anew: closing the pause menu does nothing in the race.
void setInMenu(bool inMenu);

// Increases each time a port's state changes, for the game's packet numbers.
std::uint32_t changeCount(std::uint32_t port);

// Asks for a port's rumble motors to run, at 0 (off) to 65535.
void setRumble(std::uint32_t port, std::uint16_t leftMotor, std::uint16_t rightMotor);

} // namespace game_input
