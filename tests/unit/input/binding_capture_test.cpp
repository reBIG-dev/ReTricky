#include "retricky/input/binding_capture.h"

#include "simple_test.h"

#include <string>

using retricky::input::BindingCapture;
using retricky::settings::Device;
using Answer = BindingCapture::Answer;

SDL_Event keyEvent(SDL_Scancode key, bool repeat = false) {
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = key;
    event.key.repeat = repeat;
    return event;
}

SDL_Event buttonEvent(SDL_GamepadButton button) {
    SDL_Event event{};
    event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    event.gbutton.button = static_cast<Uint8>(button);
    return event;
}

SDL_Event axisEvent(SDL_GamepadAxis axis, Sint16 value) {
    SDL_Event event{};
    event.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
    event.gaxis.axis = static_cast<Uint8>(axis);
    event.gaxis.value = value;
    return event;
}

SDL_Event clickEvent() {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    return event;
}

void nothingIsTakenWithoutAWait() {
    BindingCapture capture;
    CHECK(capture.handle(keyEvent(SDL_SCANCODE_A)) == Answer::kNotMine);
    CHECK(capture.handle(buttonEvent(SDL_GAMEPAD_BUTTON_SOUTH)) == Answer::kNotMine);
    CHECK(capture.handle(axisEvent(SDL_GAMEPAD_AXIS_LEFTX, 32767)) == Answer::kNotMine);
}

void aKeyIsChosen() {
    BindingCapture capture;
    capture.start(Device::kKeyboard);
    // Still held from starting the wait.
    CHECK(capture.handle(keyEvent(SDL_SCANCODE_RETURN, true)) == Answer::kWaiting);
    CHECK(capture.handle(keyEvent(SDL_SCANCODE_F1)) == Answer::kReserved);
    CHECK(capture.handle(keyEvent(SDL_SCANCODE_DOWN)) == Answer::kChosen);
    CHECK_EQUAL(capture.input(), std::string("Down"));
    CHECK(!capture.waiting());
    // Its repeats do not move through the menu.
    CHECK(capture.handle(keyEvent(SDL_SCANCODE_DOWN, true)) == Answer::kWaiting);
    CHECK(capture.handle(keyEvent(SDL_SCANCODE_DOWN)) == Answer::kNotMine);
}

void escapeCanBeAKey() {
    BindingCapture capture;
    capture.start(Device::kKeyboard);
    CHECK(capture.handle(keyEvent(SDL_SCANCODE_ESCAPE)) == Answer::kChosen);
    CHECK_EQUAL(capture.input(), std::string("Escape"));
}

void shouldersAndTriggersAreChosen() {
    BindingCapture capture;
    capture.start(Device::kController);
    CHECK(capture.handle(buttonEvent(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) == Answer::kChosen);
    CHECK_EQUAL(capture.input(), std::string("leftshoulder"));
    capture.start(Device::kController);
    CHECK(capture.handle(axisEvent(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 5000)) == Answer::kWaiting);
    CHECK(capture.handle(axisEvent(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 20000)) == Answer::kChosen);
    CHECK_EQUAL(capture.input(), std::string("righttrigger"));
    capture.start(Device::kController);
    CHECK(capture.handle(axisEvent(SDL_GAMEPAD_AXIS_LEFTY, -32768)) == Answer::kChosen);
    CHECK_EQUAL(capture.input(), std::string("-lefty"));
}

void theOtherDeviceCancels() {
    BindingCapture capture;
    capture.start(Device::kKeyboard);
    CHECK(capture.handle(buttonEvent(SDL_GAMEPAD_BUTTON_SOUTH)) == Answer::kWaiting);
    CHECK(capture.handle(buttonEvent(SDL_GAMEPAD_BUTTON_EAST)) == Answer::kCancelled);
    capture.start(Device::kController);
    CHECK(capture.handle(keyEvent(SDL_SCANCODE_A)) == Answer::kWaiting);
    CHECK(capture.handle(keyEvent(SDL_SCANCODE_ESCAPE)) == Answer::kCancelled);
    CHECK(!capture.waiting());
}

void aDoubleClickKeepsWaiting() {
    BindingCapture capture;
    CHECK(capture.handle(clickEvent()) == Answer::kNotMine);
    capture.start(Device::kController);
    CHECK(capture.handle(clickEvent()) == Answer::kWaiting);
    CHECK(capture.waiting());
    SDL_Delay(550);
    CHECK(capture.handle(clickEvent()) == Answer::kClickedAway);
    CHECK(!capture.waiting());
}

// Some programs show one controller to games as two.
void aButtonPressedTwiceAtOnceCountsOnce() {
    BindingCapture capture;
    capture.start(Device::kController);
    CHECK(capture.handle(buttonEvent(SDL_GAMEPAD_BUTTON_WEST)) == Answer::kChosen);
    CHECK(capture.handle(buttonEvent(SDL_GAMEPAD_BUTTON_WEST)) == Answer::kWaiting);
    CHECK(!capture.waiting());
    SDL_Delay(200);
    CHECK(capture.handle(buttonEvent(SDL_GAMEPAD_BUTTON_WEST)) == Answer::kNotMine);
}

int main() {
    RUN_TEST(nothingIsTakenWithoutAWait);
    RUN_TEST(aKeyIsChosen);
    RUN_TEST(escapeCanBeAKey);
    RUN_TEST(shouldersAndTriggersAreChosen);
    RUN_TEST(theOtherDeviceCancels);
    RUN_TEST(aDoubleClickKeepsWaiting);
    RUN_TEST(aButtonPressedTwiceAtOnceCountsOnce);
    return simple_test::finish();
}
