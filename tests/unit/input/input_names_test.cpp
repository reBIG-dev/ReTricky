#include "retricky/input/input_names.h"

#include "simple_test.h"

#include <string>

using namespace retricky;
using settings::Device;

void everyDefaultMeansSomething() {
    for (const auto& control : settings::describeControls()) {
        const std::string key = control.key;
        CHECK(key.empty() || input::keyFromName(key).has_value());
        CHECK(input::padInputFromName(control.button).has_value());
    }
}

void everyKeysNameReadsBack() {
    for (int i = 1; i < SDL_SCANCODE_COUNT; ++i) {
        const auto key = static_cast<SDL_Scancode>(i);
        const std::string name = input::keyName(key);
        if (!name.empty()) {
            CHECK(name.find('"') == std::string::npos); // The settings file could not hold it.
            CHECK(input::keyFromName(name).has_value());
            CHECK_EQUAL(input::keyName(*input::keyFromName(name)), name);
        }
    }
}

void everyButtonHasANameAndALabel() {
    for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; ++i) {
        input::PadInput button;
        button.button = static_cast<SDL_GamepadButton>(i);
        const std::string name = input::padInputName(button);
        const auto back = input::padInputFromName(name);
        CHECK(back && back->button == button.button);
        CHECK(input::inputLabel(Device::kController, name) != name);
    }
}

void triggersAndSticksHaveNames() {
    for (int i = 0; i < SDL_GAMEPAD_AXIS_COUNT; ++i) {
        for (const int direction : {-1, 1}) {
            input::PadInput axis;
            axis.axis = static_cast<SDL_GamepadAxis>(i);
            axis.direction = direction;
            const std::string name = input::padInputName(axis);
            const auto back = input::padInputFromName(name);
            CHECK(back && back->axis == axis.axis);
            CHECK(back && (back->isTrigger() || back->direction == direction));
            CHECK(input::inputLabel(Device::kController, name) != name);
        }
    }
}

void nonsenseIsNothing() {
    CHECK(!input::keyFromName("Any key"));
    CHECK(!input::keyFromName(""));
    for (const char* name : {"", "z", "leftx", "+a", "-lefttrigger", "+"}) {
        CHECK(!input::padInputFromName(name));
    }
    CHECK_EQUAL(input::inputLabel(Device::kKeyboard, ""), std::string("-"));
    CHECK_EQUAL(input::inputLabel(Device::kKeyboard, "Any key"), std::string("Any key"));
}

void buttonsAreCalledAsOnTheController() {
    CHECK_EQUAL(input::buttonLabel("ps2", "a"), std::string("Cross"));
    CHECK_EQUAL(input::buttonLabel("switch", "b"), std::string("A"));
    CHECK_EQUAL(input::buttonLabel("xbox", "a"), std::string("A"));
    CHECK_EQUAL(input::buttonLabel("ps2", "dpup"), std::string("D-Pad Up"));
    CHECK_EQUAL(input::buttonLabel("ps2", ""), std::string("-"));
}

int main() {
    RUN_TEST(buttonsAreCalledAsOnTheController);
    RUN_TEST(everyDefaultMeansSomething);
    RUN_TEST(everyKeysNameReadsBack);
    RUN_TEST(everyButtonHasANameAndALabel);
    RUN_TEST(triggersAndSticksHaveNames);
    RUN_TEST(nonsenseIsNothing);
    return simple_test::finish();
}
