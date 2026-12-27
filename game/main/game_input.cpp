#include "game_input.h"

#include "retricky/core/log.h"
#include "retricky/input/input_names.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace game_input {

namespace input = retricky::input;
namespace settings = retricky::settings;
using settings::Control;

namespace {

constexpr std::int16_t kStickFull = 32767;
constexpr int kHalfway = kStickFull / 2;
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

// See setGameListens. Only used by the window thread.
bool gameListens = true;
bool waitForRelease = false;

// See playWith. The same.
std::optional<Pad> playedPad;

bool samePad(const Pad& a, const Pad& b) {
    return a.pluggedIn == b.pluggedIn && a.buttons == b.buttons &&
           a.analogButtons == b.analogButtons && a.leftStickX == b.leftStickX &&
           a.leftStickY == b.leftStickY && a.rightStickX == b.rightStickX &&
           a.rightStickY == b.rightStickY;
}

// The player's bindings, looked up once: the key and the controller input for
// each control, if it has one. Set before the window opens, then only used by
// the window thread.
std::array<std::optional<SDL_Scancode>, settings::kControlCount> boundKeys;
std::array<std::optional<input::PadInput>, settings::kControlCount> boundInputs;

// How far each control is pressed, from 0 to kStickFull.
using Presses = std::array<int, settings::kControlCount>;

bool movesStick(Control control) {
    switch (control) {
    case Control::kLeftStickUp:
    case Control::kLeftStickDown:
    case Control::kLeftStickLeft:
    case Control::kLeftStickRight:
    case Control::kRightStickUp:
    case Control::kRightStickDown:
    case Control::kRightStickLeft:
    case Control::kRightStickRight:
        return true;
    default:
        return false;
    }
}

int pressOf(SDL_Gamepad* gamepad, const input::PadInput& bound, Control control) {
    if (bound.isButton()) {
        return SDL_GetGamepadButton(gamepad, bound.button) ? kStickFull : 0;
    }
    const int pushed = SDL_GetGamepadAxis(gamepad, bound.axis) * bound.direction;
    if (bound.isStick() && !movesStick(control)) {
        // A stick may rest a little off its middle, so as a button it is
        // either pressed or not.
        return pushed > kHalfway ? kStickFull : 0;
    }
    return std::clamp<int>(pushed, 0, kStickFull);
}

// See setMenuButtons and setInMenu.
settings::MenuButtons buttonsInMenus; // Behind the mutex.
std::atomic<bool> inMenu = true;

constexpr std::array kFaceButtons = {Control::kA, Control::kB, Control::kX, Control::kY};

// What a gamepad's face buttons do, and those that must be let go of first because
// that changed while they were held. Only used by the window thread.
struct FaceButtons {
    settings::MenuButtons meaning;
    std::array<bool, kFaceButtons.size()> ignored{};
};
std::array<FaceButtons, kPorts> faceButtons;

// Gives the game the buttons it listens for in place of those the player presses.
void applyMenuButtons(FaceButtons& face, Presses& presses) {
    const auto pressOn = [](Presses& all, Control control) -> int& {
        return all[static_cast<std::size_t>(control)];
    };

    const settings::MenuButtons before =
        std::exchange(face.meaning, inMenu ? menuButtons() : settings::MenuButtons{});
    for (const Control listenedFor : kFaceButtons) {
        const Control button = face.meaning.insteadOf(listenedFor);
        if (before.insteadOf(listenedFor) != button) {
            face.ignored[static_cast<std::size_t>(std::ranges::find(kFaceButtons, button) -
                                                  kFaceButtons.begin())] = true;
        }
    }

    for (std::size_t i = 0; i < kFaceButtons.size(); ++i) {
        int& press = pressOn(presses, kFaceButtons[i]);
        face.ignored[i] = face.ignored[i] && press > kHalfway;
        if (face.ignored[i]) {
            press = 0;
        }
    }

    Presses pressed = presses;
    for (const Control listenedFor : kFaceButtons) {
        pressOn(presses, listenedFor) = pressOn(pressed, face.meaning.insteadOf(listenedFor));
    }
}

void addGamepad(SDL_Gamepad* gamepad, Presses& presses) {
    for (std::size_t i = 0; i < presses.size(); ++i) {
        if (boundInputs[i]) {
            const int press = pressOf(gamepad, *boundInputs[i], static_cast<Control>(i));
            presses[i] = std::max(presses[i], press);
        }
    }
}

// Keys go by position on the keyboard, so they are in the same place on any
// layout.
void addKeyboard(Presses& presses) {
    const bool* keys = SDL_GetKeyboardState(nullptr);
    if (keys == nullptr) {
        return;
    }
    for (std::size_t i = 0; i < presses.size(); ++i) {
        if (boundKeys[i] && keys[*boundKeys[i]]) {
            presses[i] = kStickFull;
        }
    }
}

// The controls as the Xbox's controller reports them.
Pad padFrom(const Presses& presses) {
    const auto pressed = [&presses](Control control) {
        return presses[static_cast<std::size_t>(control)];
    };
    const auto stick = [&pressed](Control towards, Control away) {
        return static_cast<std::int16_t>(pressed(towards) - pressed(away));
    };
    Pad pad;
    pad.pluggedIn = true;

    constexpr std::array<std::pair<Control, std::uint16_t>, 8> kButtons = {{
        {Control::kDpadUp, kDpadUp},
        {Control::kDpadDown, kDpadDown},
        {Control::kDpadLeft, kDpadLeft},
        {Control::kDpadRight, kDpadRight},
        {Control::kStart, kStart},
        {Control::kBack, kBack},
        {Control::kLeftStickClick, kLeftStickClick},
        {Control::kRightStickClick, kRightStickClick},
    }};
    for (const auto& [control, button] : kButtons) {
        if (pressed(control) > kHalfway) {
            pad.buttons |= button;
        }
    }

    constexpr std::array<std::pair<Control, AnalogButton>, 8> kAnalogButtons = {{
        {Control::kA, kA},
        {Control::kB, kB},
        {Control::kX, kX},
        {Control::kY, kY},
        {Control::kWhite, kWhite},
        {Control::kBlack, kBlack},
        {Control::kLeftTrigger, kLeftTrigger},
        {Control::kRightTrigger, kRightTrigger},
    }};
    for (const auto& [control, button] : kAnalogButtons) {
        pad.analogButtons[button] =
            static_cast<std::uint8_t>(pressed(control) * kFullyPressed / kStickFull);
    }

    pad.leftStickX = stick(Control::kLeftStickRight, Control::kLeftStickLeft);
    pad.leftStickY = stick(Control::kLeftStickUp, Control::kLeftStickDown);
    pad.rightStickX = stick(Control::kRightStickRight, Control::kRightStickLeft);
    pad.rightStickY = stick(Control::kRightStickUp, Control::kRightStickDown);
    return pad;
}

// Whether a button is held. A stick may rest a little off its middle, so
// sticks do not count.
bool anythingPressed(const Pad& pad) {
    return pad.buttons != 0 || std::any_of(pad.analogButtons.begin(), pad.analogButtons.end(),
                                           [](std::uint8_t pressure) { return pressure != 0; });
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

void setBindings(const settings::Bindings& keyboard, const settings::Bindings& controller) {
    for (const settings::ControlDescription& control : settings::describeControls()) {
        const std::string& key = keyboard[control.control];
        const std::string& button = controller[control.control];
        const auto place = static_cast<std::size_t>(control.control);
        boundKeys[place] = input::keyFromName(key);
        boundInputs[place] = input::padInputFromName(button);

        if (!key.empty() && !boundKeys[place]) {
            retricky::core::logWarning("controllers", std::string(control.label) +
                                                          ": there is no key \"" + key + "\"");
        }

        if (!button.empty() && !boundInputs[place]) {
            retricky::core::logWarning("controllers", std::string(control.label) +
                                                          ": there is no controller button \"" +
                                                          button + "\"");
        }
    }
}

void setMenuButtons(const settings::MenuButtons& buttons) {
    std::lock_guard lock(mutex);
    buttonsInMenus = buttons;
}

settings::MenuButtons menuButtons() {
    std::lock_guard lock(mutex);
    return buttonsInMenus;
}

void setInMenu(bool isInMenu) {
    inMenu = isInMenu;
}

void setGameListens(bool listens) {
    if (!listens) {
        waitForRelease = true;
    }
    gameListens = listens;
}

void playWith(const Pad& pad) {
    playedPad = pad;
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
        const bool hasKeyboard = port == 0;
        if (gamepads[port] == nullptr && !hasKeyboard) {
            continue;
        }

        Presses presses{};
        if (gamepads[port] != nullptr) {
            addGamepad(gamepads[port], presses);
            applyMenuButtons(faceButtons[port], presses);
        }

        if (hasKeyboard) {
            addKeyboard(presses);
        }

        now[port] = padFrom(presses);
    }

    if (waitForRelease && gameListens) {
        waitForRelease = std::any_of(now.begin(), now.end(), anythingPressed);
    }

    if (!gameListens || waitForRelease) {
        for (Pad& pad : now) {
            const bool pluggedIn = pad.pluggedIn;
            pad = Pad{};
            pad.pluggedIn = pluggedIn;
        }
    }

    if (playedPad) {
        now = {};
        now[0] = *playedPad;
    }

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
