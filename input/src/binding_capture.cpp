#include "retricky/input/binding_capture.h"

#include "retricky/input/input_names.h"

#include <algorithm>
#include <cstdlib>

namespace retricky::input {

namespace {

// In milliseconds.
constexpr Uint64 kPatience = 5000;
constexpr Uint64 kDoubleClick = 500;
constexpr Uint64 kSameButton = 150;
// How far a stick or trigger must be pushed to count, out of 32767.
constexpr int kPushed = 16384;

// F1 opens the settings menu, F2 takes a screenshot and F10 switches soft
// shadows, whatever the game's keys are.
bool isReserved(SDL_Scancode key) {
    return key == SDL_SCANCODE_F1 || key == SDL_SCANCODE_F2 || key == SDL_SCANCODE_F10;
}

} // namespace

void BindingCapture::start(settings::Device device) {
    device_ = device;
    startedAt_ = SDL_GetTicks();
    giveUpAt_ = startedAt_ + kPatience;
    alreadyPushed_.clear();
    int count = 0;
    SDL_JoystickID* pads = SDL_GetGamepads(&count);
    for (int i = 0; pads != nullptr && i < count; ++i) {
        SDL_Gamepad* pad = SDL_GetGamepadFromID(pads[i]);
        for (Uint8 axis = 0; pad != nullptr && axis < SDL_GAMEPAD_AXIS_COUNT; ++axis) {
            if (std::abs(SDL_GetGamepadAxis(pad, static_cast<SDL_GamepadAxis>(axis))) >= kPushed) {
                alreadyPushed_.emplace_back(pads[i], axis);
            }
        }
    }
    SDL_free(pads);
}

BindingCapture::Answer BindingCapture::handle(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
        return handleKey(event.key);
    case SDL_EVENT_KEY_UP:
        if (event.key.scancode == chosenKey_) {
            chosenKey_ = SDL_SCANCODE_UNKNOWN;
        }

        return Answer::kNotMine;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        return handleButton(event.gbutton);
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        return handleAxis(event.gaxis);
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (!waiting()) {
            return Answer::kNotMine;
        }

        if (SDL_GetTicks() - startedAt_ < kDoubleClick) {
            return Answer::kWaiting;
        }

        cancel();
        return Answer::kClickedAway;
    default:
        return Answer::kNotMine;
    }
}

BindingCapture::Answer BindingCapture::handleKey(const SDL_KeyboardEvent& key) {
    if (key.repeat && key.scancode == chosenKey_) {
        return Answer::kWaiting;
    }

    if (!waiting()) {
        return Answer::kNotMine;
    }

    if (key.repeat) {
        return Answer::kWaiting; // Such as the key that started the wait.
    }

    if (device_ == settings::Device::kController) {
        if (key.scancode != SDL_SCANCODE_ESCAPE) {
            return Answer::kWaiting;
        }

        cancel();
        return Answer::kCancelled;
    }

    const std::string name = keyName(key.scancode);
    if (isReserved(key.scancode) || name.empty()) {
        giveUpAt_ = SDL_GetTicks() + kPatience;
        return Answer::kReserved;
    }

    chosenKey_ = key.scancode;
    return choose(name);
}

BindingCapture::Answer BindingCapture::handleButton(const SDL_GamepadButtonEvent& button) {
    if (button.button == chosenButton_ && SDL_GetTicks() < sameButtonUntil_) {
        return Answer::kWaiting;
    }

    if (!waiting()) {
        return Answer::kNotMine;
    }

    if (device_ == settings::Device::kKeyboard) {
        if (button.button != SDL_GAMEPAD_BUTTON_EAST) {
            return Answer::kWaiting;
        }

        cancel();
        return Answer::kCancelled;
    }

    PadInput pressed;
    pressed.button = static_cast<SDL_GamepadButton>(button.button);
    chosenButton_ = button.button;
    sameButtonUntil_ = SDL_GetTicks() + kSameButton;
    return choose(padInputName(pressed));
}

BindingCapture::Answer BindingCapture::handleAxis(const SDL_GamepadAxisEvent& axis) {
    if (device_ != settings::Device::kController) {
        return Answer::kNotMine;
    }

    const auto before =
        std::find(alreadyPushed_.begin(), alreadyPushed_.end(), PadAxis{axis.which, axis.axis});
    if (std::abs(axis.value) < kPushed) {
        if (before != alreadyPushed_.end()) {
            alreadyPushed_.erase(before);
        }

        return Answer::kWaiting;
    }

    if (before != alreadyPushed_.end()) {
        return Answer::kWaiting;
    }

    PadInput pushed;
    pushed.axis = static_cast<SDL_GamepadAxis>(axis.axis);
    pushed.direction = axis.value < 0 ? -1 : 1;
    return choose(padInputName(pushed));
}

BindingCapture::Answer BindingCapture::choose(const std::string& name) {
    input_ = name;
    cancel();
    return Answer::kChosen;
}

bool BindingCapture::gaveUp() {
    if (!waiting() || SDL_GetTicks() < giveUpAt_) {
        return false;
    }
    cancel();
    return true;
}

int BindingCapture::secondsLeft() const {
    const Uint64 now = SDL_GetTicks();
    return now >= giveUpAt_ ? 1 : static_cast<int>((giveUpAt_ - now + 999) / 1000);
}

} // namespace retricky::input
