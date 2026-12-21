#include "launcher_input.h"

namespace retricky::launcher {

namespace {

using Move = LauncherScreens::Move;

// How far a stick must be pushed to count, out of 32767.
constexpr Sint16 kStickPushed = 16000;
// A held direction moves again after this long, then every kRepeatEvery.
constexpr Uint64 kFirstRepeat = 400;
constexpr Uint64 kRepeatEvery = 120;

std::optional<Move> moveForKey(SDL_Keycode key, SDL_Keymod modifiers) {
    switch (key) {
    case SDLK_UP:
        return Move::kUp;
    case SDLK_DOWN:
        return Move::kDown;
    case SDLK_LEFT:
        return Move::kLeft;
    case SDLK_RIGHT:
        return Move::kRight;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_SPACE:
        return Move::kAccept;
    case SDLK_ESCAPE:
    case SDLK_BACKSPACE:
        return Move::kBack;
    case SDLK_PAGEUP:
        return Move::kPreviousTab;
    case SDLK_PAGEDOWN:
        return Move::kNextTab;
    case SDLK_TAB:
        return (modifiers & SDL_KMOD_SHIFT) != 0 ? Move::kPreviousTab : Move::kNextTab;
    default:
        return std::nullopt;
    }
}

std::optional<Move> moveForButton(Uint8 button) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH:
    case SDL_GAMEPAD_BUTTON_START:
        return Move::kAccept;
    case SDL_GAMEPAD_BUTTON_EAST:
        return Move::kBack;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
        return Move::kPreviousTab;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
        return Move::kNextTab;
    default:
        return std::nullopt;
    }
}

} // namespace

LauncherInput::~LauncherInput() {
    int count = 0;
    SDL_JoystickID* pads = SDL_GetGamepads(&count);
    for (int i = 0; pads != nullptr && i < count; ++i) {
        if (SDL_Gamepad* pad = SDL_GetGamepadFromID(pads[i])) {
            SDL_CloseGamepad(pad);
        }
    }
    SDL_free(pads);
}

bool LauncherInput::handle(const SDL_Event& event, LauncherScreens& screens) {
    switch (event.type) {
    case SDL_EVENT_GAMEPAD_ADDED:
        // Gamepads already plugged in arrive as "added" events too.
        SDL_OpenGamepad(event.gdevice.which);
        return false;
    case SDL_EVENT_KEY_DOWN:
        if (const std::optional<Move> move = moveForKey(event.key.key, event.key.mod)) {
            screens.press(*move);
            return true;
        }
        return false;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (const std::optional<Move> move = moveForButton(event.gbutton.button)) {
            screens.press(*move);
            return true;
        }
        return false;
    case SDL_EVENT_MOUSE_MOTION:
        screens.mouseMoved();
        return false;
    default:
        return false;
    }
}

std::optional<Move> LauncherInput::heldDirection() const {
    int count = 0;
    SDL_JoystickID* pads = SDL_GetGamepads(&count);
    std::optional<Move> direction;
    for (int i = 0; pads != nullptr && i < count && !direction; ++i) {
        SDL_Gamepad* pad = SDL_GetGamepadFromID(pads[i]);
        if (pad == nullptr) {
            continue;
        }
        const Sint16 across = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
        const Sint16 down = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
        if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP) || down < -kStickPushed) {
            direction = Move::kUp;
        } else if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN) || down > kStickPushed) {
            direction = Move::kDown;
        } else if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT) ||
                   across < -kStickPushed) {
            direction = Move::kLeft;
        } else if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) ||
                   across > kStickPushed) {
            direction = Move::kRight;
        }
    }
    SDL_free(pads);
    return direction;
}

bool LauncherInput::update(LauncherScreens& screens) {
    const std::optional<Move> direction = heldDirection();
    const Uint64 now = SDL_GetTicks();
    bool moved = false;
    if (direction != held_) {
        // Newly pushed: move straight away.
        if (direction) {
            screens.press(*direction);
            nextRepeat_ = now + kFirstRepeat;
            moved = true;
        }
    } else if (direction && now >= nextRepeat_) {
        screens.press(*direction);
        nextRepeat_ = now + kRepeatEvery;
        moved = true;
    }
    held_ = direction;
    return moved;
}

} // namespace retricky::launcher
