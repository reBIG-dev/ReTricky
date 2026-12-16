#include "game_input.h"

#include "retricky/core/log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdlib>
#include <mutex>
#include <string>

namespace game_input {

namespace {

constexpr std::int16_t kStickFull = 32767;
constexpr std::uint8_t kFullyPressed = 255;

// How long a rumble request lasts if the game never changes it.
constexpr Uint32 kRumbleMilliseconds = 5000;

struct RumbleRequest {
    std::uint16_t leftMotor = 0;
    std::uint16_t rightMotor = 0;
    bool changed = false;
};

std::mutex mutex;
std::array<Pad, kPorts> pads;
std::array<std::uint32_t, kPorts> changes{};
std::array<RumbleRequest, kPorts> rumble;

// Owned by the window thread: the gamepad driving each port, if any.
std::array<SDL_Gamepad*, kPorts> gamepads{};

bool samePad(const Pad& a, const Pad& b) {
    return a.pluggedIn == b.pluggedIn && a.buttons == b.buttons &&
           a.analogButtons == b.analogButtons && a.leftStickX == b.leftStickX &&
           a.leftStickY == b.leftStickY && a.rightStickX == b.rightStickX &&
           a.rightStickY == b.rightStickY;
}

std::uint8_t pressure(bool pressed) {
    return pressed ? kFullyPressed : 0;
}

// SDL's sticks have down as positive; the Xbox's have up as positive.
std::int16_t flipped(Sint16 value) {
    return static_cast<std::int16_t>(-std::max<int>(value, -kStickFull));
}

// SDL's triggers go from 0 to 32767; the Xbox's from 0 to 255.
std::uint8_t triggerPressure(Sint16 value) {
    return static_cast<std::uint8_t>(std::max<int>(value, 0) * kFullyPressed / kStickFull);
}

// Reads one gamepad, laid out like an Xbox controller: the face buttons by
// position, white on the left shoulder and black on the right shoulder.
Pad readGamepad(SDL_Gamepad* gamepad) {
    Pad pad;
    pad.pluggedIn = true;
    const auto held = [gamepad](SDL_GamepadButton button) {
        return SDL_GetGamepadButton(gamepad, button);
    };
    const auto set = [&pad](bool pressed, std::uint16_t button) {
        if (pressed) {
            pad.buttons |= button;
        }
    };
    set(held(SDL_GAMEPAD_BUTTON_DPAD_UP), kDpadUp);
    set(held(SDL_GAMEPAD_BUTTON_DPAD_DOWN), kDpadDown);
    set(held(SDL_GAMEPAD_BUTTON_DPAD_LEFT), kDpadLeft);
    set(held(SDL_GAMEPAD_BUTTON_DPAD_RIGHT), kDpadRight);
    set(held(SDL_GAMEPAD_BUTTON_START), kStart);
    set(held(SDL_GAMEPAD_BUTTON_BACK), kBack);
    set(held(SDL_GAMEPAD_BUTTON_LEFT_STICK), kLeftStickClick);
    set(held(SDL_GAMEPAD_BUTTON_RIGHT_STICK), kRightStickClick);

    pad.analogButtons[kA] = pressure(held(SDL_GAMEPAD_BUTTON_SOUTH));
    pad.analogButtons[kB] = pressure(held(SDL_GAMEPAD_BUTTON_EAST));
    pad.analogButtons[kX] = pressure(held(SDL_GAMEPAD_BUTTON_WEST));
    pad.analogButtons[kY] = pressure(held(SDL_GAMEPAD_BUTTON_NORTH));
    pad.analogButtons[kWhite] = pressure(held(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER));
    pad.analogButtons[kBlack] = pressure(held(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER));
    pad.analogButtons[kLeftTrigger] =
        triggerPressure(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER));
    pad.analogButtons[kRightTrigger] =
        triggerPressure(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));

    pad.leftStickX = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX);
    pad.leftStickY = flipped(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTY));
    pad.rightStickX = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTX);
    pad.rightStickY = flipped(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTY));
    return pad;
}

// Adds the keyboard to port 1. Keys go by position on the keyboard, so they
// are in the same place on any layout:
//   arrow keys       left stick        Enter        Start
//   Space            A                 Escape       B
//   E                X                 R            Y
//   Q                white             F            black
//   Left Shift       left trigger      Left Ctrl    right trigger
//   Tab              Back
void addKeyboard(Pad& pad) {
    const bool* keys = SDL_GetKeyboardState(nullptr);
    if (keys == nullptr) {
        return;
    }
    const auto press = [&pad](bool pressed, AnalogButton button) {
        if (pressed) {
            pad.analogButtons[button] = kFullyPressed;
        }
    };
    press(keys[SDL_SCANCODE_SPACE], kA);
    press(keys[SDL_SCANCODE_ESCAPE], kB);
    press(keys[SDL_SCANCODE_E], kX);
    press(keys[SDL_SCANCODE_R], kY);
    press(keys[SDL_SCANCODE_Q], kWhite);
    press(keys[SDL_SCANCODE_F], kBlack);
    press(keys[SDL_SCANCODE_LSHIFT], kLeftTrigger);
    press(keys[SDL_SCANCODE_LCTRL], kRightTrigger);
    if (keys[SDL_SCANCODE_RETURN]) {
        pad.buttons |= kStart;
    }
    if (keys[SDL_SCANCODE_TAB]) {
        pad.buttons |= kBack;
    }

    const int across = (keys[SDL_SCANCODE_RIGHT] ? 1 : 0) - (keys[SDL_SCANCODE_LEFT] ? 1 : 0);
    const int upwards = (keys[SDL_SCANCODE_UP] ? 1 : 0) - (keys[SDL_SCANCODE_DOWN] ? 1 : 0);
    if (across != 0) {
        pad.leftStickX = static_cast<std::int16_t>(across * kStickFull);
    }
    if (upwards != 0) {
        pad.leftStickY = static_cast<std::int16_t>(upwards * kStickFull);
    }
}

void plugIn(SDL_JoystickID id) {
    for (SDL_Gamepad* gamepad : gamepads) {
        if (gamepad != nullptr && SDL_GetGamepadID(gamepad) == id) {
            return; // Already in a port.
        }
    }
    const auto freePort = std::find(gamepads.begin(), gamepads.end(), nullptr);
    if (freePort == gamepads.end()) {
        return; // All four ports are in use.
    }
    SDL_Gamepad* gamepad = SDL_OpenGamepad(id);
    if (gamepad == nullptr) {
        retricky::core::logWarning("controllers",
                                   std::string("Could not open a gamepad: ") + SDL_GetError());
        return;
    }
    *freePort = gamepad;
    const char* name = SDL_GetGamepadName(gamepad);
    retricky::core::logInfo("controllers", std::string(name != nullptr ? name : "A gamepad") +
                                               " is in port " +
                                               std::to_string(freePort - gamepads.begin() + 1));
}

void unplug(SDL_JoystickID id) {
    for (SDL_Gamepad*& gamepad : gamepads) {
        if (gamepad != nullptr && SDL_GetGamepadID(gamepad) == id) {
            SDL_CloseGamepad(gamepad);
            gamepad = nullptr;
            retricky::core::logInfo("controllers", "A gamepad was removed");
        }
    }
}

} // namespace

void start() {
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        retricky::core::logWarning("controllers",
                                   std::string("Gamepads are not available: ") + SDL_GetError());
    }
    // Gamepads already plugged in arrive as "added" events too.
}

void handleEvent(const SDL_Event& event) {
    if (event.type == SDL_EVENT_GAMEPAD_ADDED) {
        plugIn(event.gdevice.which);
    } else if (event.type == SDL_EVENT_GAMEPAD_REMOVED) {
        unplug(event.gdevice.which);
    }
}

void update() {
    std::array<Pad, kPorts> now{};
    for (std::uint32_t port = 0; port < kPorts; ++port) {
        if (gamepads[port] != nullptr) {
            now[port] = readGamepad(gamepads[port]);
        }
    }
    now[0].pluggedIn = true;
    addKeyboard(now[0]);

    std::array<RumbleRequest, kPorts> wanted;
    {
        std::lock_guard lock(mutex);
        for (std::uint32_t port = 0; port < kPorts; ++port) {
            if (!samePad(pads[port], now[port])) {
                pads[port] = now[port];
                ++changes[port];
            }
            wanted[port] = rumble[port];
            rumble[port].changed = false;
        }
    }
    for (std::uint32_t port = 0; port < kPorts; ++port) {
        if (wanted[port].changed && gamepads[port] != nullptr) {
            SDL_RumbleGamepad(gamepads[port], wanted[port].leftMotor, wanted[port].rightMotor,
                              kRumbleMilliseconds);
        }
    }
}

Pad readPad(std::uint32_t port) {
    std::lock_guard lock(mutex);
    return pads[port];
}

std::uint32_t changeCount(std::uint32_t port) {
    std::lock_guard lock(mutex);
    return changes[port];
}

void setRumble(std::uint32_t port, std::uint16_t leftMotor, std::uint16_t rightMotor) {
    std::lock_guard lock(mutex);
    rumble[port] = RumbleRequest{leftMotor, rightMotor, true};
}

} // namespace game_input
