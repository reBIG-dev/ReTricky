// Plays on a make-believe controller and checks what the game would read.
#include "game_input.h"

#include "simple_test.h"

#include <SDL3/SDL.h>

#include <string>
#include <utility>

using namespace retricky::settings;

namespace {

SDL_Joystick* joystick = nullptr;

bool plugInAController() {
    SDL_VirtualJoystickDesc description;
    SDL_INIT_INTERFACE(&description);
    description.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    description.naxes = SDL_GAMEPAD_AXIS_COUNT;
    description.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&description);
    joystick = id != 0 ? SDL_OpenJoystick(id) : nullptr;

    if (joystick == nullptr) {
        return false;
    }

    for (int axis = 0; axis < SDL_GAMEPAD_AXIS_COUNT; ++axis) {
        SDL_SetJoystickVirtualAxis(joystick, axis, 0);
    }

    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    return true;
}

game_input::Pad read() {
    SDL_UpdateJoysticks();
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        game_input::handleEvent(event);
    }
    game_input::update();
    return game_input::readPad(0);
}

void hold(SDL_GamepadButton button, bool held) {
    SDL_SetJoystickVirtualButton(joystick, button, held);
}

} // namespace

void theDefaultsAreAnXboxController() {
    game_input::setBindings(Bindings(Device::kKeyboard), Bindings(Device::kController));
    hold(SDL_GAMEPAD_BUTTON_SOUTH, true);
    hold(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true);
    hold(SDL_GAMEPAD_BUTTON_START, true);
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MAX);
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 12000);
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTY, SDL_JOYSTICK_AXIS_MIN);
    const game_input::Pad pad = read();
    CHECK_EQUAL(int{pad.analogButtons[game_input::kA]}, 255);
    CHECK_EQUAL(int{pad.analogButtons[game_input::kWhite]}, 255);
    CHECK_EQUAL(int{pad.analogButtons[game_input::kBlack]}, 0);
    CHECK_EQUAL(int{pad.analogButtons[game_input::kLeftTrigger]}, 0);
    CHECK_EQUAL(int{pad.analogButtons[game_input::kRightTrigger]}, 255);
    CHECK_EQUAL(pad.buttons, game_input::kStart);
    CHECK_EQUAL(int{pad.leftStickX}, 12000);
    CHECK_EQUAL(int{pad.leftStickY}, 32767); // The Xbox's up is positive.
}

void shouldersTriggersAndSticksCanBeAnything() {
    Bindings buttons(Device::kController);
    buttons.swapIn(Control::kLeftTrigger, "leftshoulder"); // White is now L2.
    buttons.swapIn(Control::kDpadUp, "righttrigger");
    buttons.swapIn(Control::kB, "+leftx");
    buttons.swapIn(Control::kLeftStickLeft, "a");
    game_input::setBindings(Bindings(Device::kKeyboard), buttons);
    const game_input::Pad pad = read(); // Still held as in the test before.
    CHECK_EQUAL(int{pad.analogButtons[game_input::kLeftTrigger]}, 255);
    CHECK_EQUAL(int{pad.analogButtons[game_input::kWhite]}, 0);
    CHECK_EQUAL(int{pad.analogButtons[game_input::kRightTrigger]}, 0);
    CHECK_EQUAL(pad.buttons, game_input::kStart | game_input::kDpadUp);
    CHECK_EQUAL(int{pad.analogButtons[game_input::kB]}, 0); // Not pushed halfway.
    CHECK_EQUAL(int{pad.leftStickX}, -32767);

    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 20000);
    CHECK_EQUAL(int{read().analogButtons[game_input::kB]}, 255);
}

void aWrongNameOnlyLosesThatControl() {
    Bindings buttons(Device::kController);
    buttons.set(Control::kA, "no such button");
    game_input::setBindings(Bindings(Device::kKeyboard), buttons);
    const game_input::Pad pad = read();
    CHECK_EQUAL(int{pad.analogButtons[game_input::kA]}, 0);
    CHECK_EQUAL(int{pad.analogButtons[game_input::kWhite]}, 255);
}

void otherButtonsAnswerInTheMenus() {
    const auto faceOf = [](const game_input::Pad& pad) {
        std::string pressed;
        for (const auto& [button, name] :
             {std::pair{game_input::kA, 'a'}, std::pair{game_input::kB, 'b'},
              std::pair{game_input::kX, 'x'}, std::pair{game_input::kY, 'y'}}) {
            if (pad.analogButtons[button] != 0) {
                pressed += name;
            }
        }

        return pressed;
    };

    game_input::setBindings(Bindings(Device::kKeyboard), Bindings(Device::kController));
    hold(SDL_GAMEPAD_BUTTON_SOUTH, false);
    read();
    game_input::setMenuButtons(menuButtons("ps2", false));
    read();
    hold(SDL_GAMEPAD_BUTTON_NORTH, true); // Triangle goes back, which is B for the game.
    CHECK_EQUAL(faceOf(read()), std::string("b"));

    // Into the race with it held: nothing, until it is pressed again.
    game_input::setInMenu(false);
    CHECK_EQUAL(faceOf(read()), std::string());
    CHECK_EQUAL(faceOf(read()), std::string());
    hold(SDL_GAMEPAD_BUTTON_NORTH, false);
    read();
    hold(SDL_GAMEPAD_BUTTON_NORTH, true);
    CHECK_EQUAL(faceOf(read()), std::string("y"));

    // And back into a menu. A button that does the same in both stays pressed.
    hold(SDL_GAMEPAD_BUTTON_SOUTH, true);
    CHECK_EQUAL(faceOf(read()), std::string("ay"));
    game_input::setInMenu(true);
    CHECK_EQUAL(faceOf(read()), std::string("a"));

    hold(SDL_GAMEPAD_BUTTON_NORTH, false);
    hold(SDL_GAMEPAD_BUTTON_SOUTH, false);
    game_input::setMenuButtons({});
    read();
}

int main() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD) || !plugInAController()) {
        std::printf("Skipped: no make-believe controller here (%s)\n", SDL_GetError());
        return 0;
    }
    game_input::start();
    read(); // SDL first has to see the triggers at rest.
    RUN_TEST(theDefaultsAreAnXboxController);
    RUN_TEST(shouldersTriggersAndSticksCanBeAnything);
    RUN_TEST(aWrongNameOnlyLosesThatControl);
    RUN_TEST(otherButtonsAnswerInTheMenus);
    return simple_test::finish();
}
