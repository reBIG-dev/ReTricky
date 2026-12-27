#include "retricky/settings/controls.h"

#include "retricky/settings/game_settings.h"

#include "simple_test.h"

#include <algorithm>
#include <set>
#include <string>

using retricky::settings::Bindings;
using retricky::settings::Control;
using retricky::settings::describeControls;
using retricky::settings::Device;
using retricky::settings::GameSettings;

void theListIsInTheOrderOfTheEnum() {
    std::set<std::string> names;
    for (std::size_t i = 0; i < describeControls().size(); ++i) {
        CHECK_EQUAL(static_cast<std::size_t>(describeControls()[i].control), i);
        CHECK(names.insert(describeControls()[i].settingName).second);
    }
}

void noDefaultIsUsedTwice() {
    for (const Device device : {Device::kKeyboard, Device::kController}) {
        const Bindings bindings(device);
        std::set<std::string> used;
        for (const auto& control : describeControls()) {
            const std::string& input = bindings[control.control];
            CHECK(input.empty() || used.insert(input).second);
        }
    }
}

void anInputInUseSwapsPlaces() {
    Bindings keys(Device::kKeyboard);
    keys.swapIn(Control::kA, "E"); // Was X's.
    CHECK_EQUAL(keys[Control::kA], std::string("E"));
    CHECK_EQUAL(keys[Control::kX], std::string("Space"));
    keys.swapIn(Control::kDpadUp, "E"); // Had none, so A is left without.
    CHECK_EQUAL(keys[Control::kDpadUp], std::string("E"));
    CHECK_EQUAL(keys[Control::kA], std::string(""));
}

void choosingTheSameInputChangesNothing() {
    Bindings keys(Device::kKeyboard);
    keys.swapIn(Control::kA, "Space");
    CHECK(keys == Bindings(Device::kKeyboard));
}

void anInputCanBeTakenAway() {
    Bindings keys(Device::kKeyboard);
    keys.swapIn(Control::kA, "");
    CHECK_EQUAL(keys[Control::kA], std::string(""));
    keys.swapIn(Control::kB, "");
    CHECK_EQUAL(keys[Control::kX], std::string("E"));
}

void theFileKeepsThem() {
    GameSettings settings;
    settings.keyboard.set(Control::kA, "\\"); // Keys whose names are signs.
    settings.keyboard.set(Control::kB, "#");
    settings.keyboard.set(Control::kX, "=");
    settings.keyboard.set(Control::kY, "");
    settings.controller().set(Control::kWhite, "righttrigger");
    settings.controller().set(Control::kBack, "-rightx");
    const auto result = retricky::settings::gameSettingsFromText(settings.fileText());
    CHECK(result.messages.empty());
    CHECK(result.settings == settings);
}

void anOldFileWithoutControlsGetsTheDefaults() {
    const auto result = retricky::settings::gameSettingsFromText("[display]\nvsync = true\n");
    CHECK(result.messages.empty());
    CHECK(result.settings.keyboard == Bindings(Device::kKeyboard));
    CHECK(result.settings.controllers == GameSettings::defaultControllers());
}

void anUnknownControlIsReported() {
    const auto result = retricky::settings::gameSettingsFromText("[keyboard]\nz = \"Z\"\n");
    CHECK_EQUAL(result.messages.size(), std::size_t{1});
}

void theProfilesGoRound() {
    using retricky::settings::profileAfter;
    CHECK_EQUAL(profileAfter("xbox", 1), std::string("xbox_alt"));
    CHECK_EQUAL(profileAfter("xbox", -1), std::string("switch"));
    CHECK_EQUAL(profileAfter("switch", 1), std::string("xbox"));
    for (const auto& profile : retricky::settings::controllerProfiles()) {
        GameSettings settings;
        settings.controllerProfile = profile.value;
        const auto result = retricky::settings::gameSettingsFromText(settings.fileText());
        CHECK(result.messages.empty());
        CHECK(result.settings == settings);
    }
}

void everyProfileStartsWithTheSameButtons() {
    const GameSettings settings;
    const Bindings buttons(Device::kController);
    CHECK_EQUAL(buttons[Control::kX], std::string("x"));
    CHECK_EQUAL(buttons[Control::kWhite], std::string("leftshoulder"));
    CHECK_EQUAL(buttons[Control::kBlack], std::string("rightshoulder"));
    CHECK_EQUAL(buttons[Control::kBack], std::string("back"));
    for (const Bindings& ofProfile : settings.controllers) {
        CHECK(ofProfile == buttons);
    }
}

void changingAProfileLeavesTheOthersAlone() {
    GameSettings settings;
    settings.controllerProfile = "ps2";
    settings.controller().swapIn(Control::kA, "b");
    const auto result = retricky::settings::gameSettingsFromText(settings.fileText());
    CHECK(result.messages.empty());
    CHECK(result.settings == settings);
    settings.controllerProfile = "xbox";
    CHECK_EQUAL(settings.controller()[Control::kA], std::string("a"));
}

void anAltProfileIsTheSameController() {
    using retricky::settings::consoleOf;
    CHECK_EQUAL(consoleOf("ps2"), std::string("ps2"));
    CHECK_EQUAL(consoleOf("xbox_alt"), std::string("xbox"));
    CHECK_EQUAL(consoleOf("gamecube_alt"), std::string("gamecube"));
}

// The names of a profile's first ten rows, the buttons.
std::string buttonNames(const std::string& profile) {
    std::string names;
    for (const auto& shown : retricky::settings::shownControls(profile)) {
        if (names.size() > 0) {
            names += ", ";
        }
        names += shown.name;
        if (shown.control == Control::kBack) {
            break;
        }
    }
    return names;
}

void theButtonsAreCalledAsOnTheController() {
    const std::string others = ", Left Bumper, Right Bumper, Left Trigger, Right Trigger, "
                               "Start, Select";
    for (const char* profile :
         {"xbox", "xbox_alt", "xbox360", "gamecube", "gamecube_alt", "switch"}) {
        CHECK_EQUAL(buttonNames(profile), "A, B, X, Y" + others);
    }
    CHECK_EQUAL(buttonNames("ps2"), "Cross, Circle, Square, Triangle" + others);
}

void everyControlIsShownOnce() {
    for (const auto& profile : retricky::settings::controllerProfiles()) {
        std::set<Control> controls;
        for (const auto& shown : retricky::settings::shownControls(profile.value)) {
            CHECK(controls.insert(shown.control).second);
        }
        CHECK_EQUAL(controls.size(), retricky::settings::kControlCount);
    }
}

// What boosts on the PS2's is the left one of the four, whatever its letter.
void theFaceButtonsGoByPosition() {
    const auto letterOf = [](const char* profile, Control control) {
        const auto shown = retricky::settings::shownControls(profile);
        const auto row =
            std::ranges::find(shown, control, &retricky::settings::ShownControl::control);
        return std::string(row->name);
    };
    CHECK_EQUAL(letterOf("ps2", Control::kX), std::string("Square"));
    CHECK_EQUAL(letterOf("xbox360", Control::kX), std::string("X"));
    CHECK_EQUAL(letterOf("gamecube", Control::kX), std::string("B"));
    CHECK_EQUAL(letterOf("switch", Control::kX), std::string("Y"));
    CHECK_EQUAL(letterOf("switch", Control::kA), std::string("B"));
}

void anOlderFilesButtonsGoToItsProfile() {
    const auto result = retricky::settings::gameSettingsFromText(
        "[game]\ncontroller_profile = \"xbox\"\n[controller]\n"
        "a = \"x\"\nx = \"a\"\nwhite = \"leftshoulder\"\n");
    CHECK(result.messages.empty());
    CHECK_EQUAL(result.settings.controller()[Control::kA], std::string("x"));
    CHECK_EQUAL(result.settings.controller()[Control::kX], std::string("a"));
    CHECK_EQUAL(result.settings.controller()[Control::kWhite], std::string("leftshoulder"));
    CHECK(result.settings.controllers[retricky::settings::profileNumber("xbox360")] ==
          Bindings(Device::kController));
}

// When each profile had defaults of its own, the file held those too.
void onlyChangedButtonsAreKeptFromAnOlderFile() {
    const auto result = retricky::settings::gameSettingsFromText(
        "[controller_xbox]\nwhite = \"\"\nblack = \"\"\n"
        "[controller_xbox_alt]\nwhite = \"leftshoulder\"\nblack = \"rightshoulder\"\n"
        "[controller_gamecube]\nb = \"x\"\nx = \"y\"\ny = \"rightshoulder\"\nwhite = \"\"\n"
        "black = \"b\"\nback = \"y\"\nstart = \"back\"\n"
        "left_stick_click = \"\"\nright_stick_click = \"\"\n"
        "[controller_switch]\na = \"b\"\nb = \"a\"\nx = \"y\"\ny = \"x\"\n"
        "white = \"\"\n");
    CHECK(result.messages.empty());
    const auto buttonsOf = [&](const char* profile) {
        return result.settings.controllers[retricky::settings::profileNumber(profile)];
    };

    Bindings expected(Device::kController);
    CHECK(buttonsOf("xbox") == expected);
    CHECK(buttonsOf("xbox_alt") == expected);
    expected.swapIn(Control::kStart, "back");
    CHECK(buttonsOf("gamecube") == expected);
    expected = Bindings(Device::kController);
    expected.set(Control::kWhite, "");
    CHECK(buttonsOf("switch") == expected);

    // The file is up to date once it is written again: now nothing is a leftover.
    GameSettings settings;
    settings.controller().set(Control::kWhite, "");
    CHECK(retricky::settings::gameSettingsFromText(settings.fileText()).settings == settings);
}

void goingBackIsOnTriangleOrB() {
    using retricky::settings::menuButtons;
    // The names go by position: see theFaceButtonsGoByPosition.
    CHECK(menuButtons("ps2", false).back == Control::kY);      // Triangle
    CHECK(menuButtons("ps2", true).back == Control::kB);       // Circle
    CHECK(menuButtons("gamecube", false).back == Control::kX); // B, on the left
    CHECK(menuButtons("gamecube", true).back == Control::kY);
    CHECK(menuButtons("switch", false).back == Control::kA); // B, the lowest
    CHECK(menuButtons("switch", true).back == Control::kX);  // Y
    for (const char* profile : {"xbox", "xbox_alt", "xbox360"}) {
        CHECK(menuButtons(profile, false) == retricky::settings::MenuButtons{});
        CHECK(menuButtons(profile, true).back == Control::kY);
    }
}

void everyMenuButtonIsAnotherOne() {
    for (const auto& profile : retricky::settings::controllerProfiles()) {
        for (const bool swapped : {false, true}) {
            const auto buttons = retricky::settings::menuButtons(profile.value, swapped);
            std::set<Control> used;
            for (const Control control :
                 {Control::kA, Control::kB, Control::kX, Control::kY, Control::kStart}) {
                used.insert(buttons.insteadOf(control));
            }
            CHECK_EQUAL(used.size(), std::size_t{5});
            CHECK(buttons.insteadOf(Control::kStart) == Control::kStart);
            // Swapping does not touch the button that selects.
            CHECK(buttons.select ==
                  retricky::settings::menuButtons(profile.value, !swapped).select);
        }
    }
}

void theOldKeyboardProfileBecomesTheXbox() {
    const auto result =
        retricky::settings::gameSettingsFromText("[game]\ncontroller_profile = \"keyboard\"\n");
    CHECK(result.messages.empty());
    CHECK_EQUAL(result.settings.controllerProfile, std::string("xbox"));
}

int main() {
    RUN_TEST(everyProfileStartsWithTheSameButtons);
    RUN_TEST(changingAProfileLeavesTheOthersAlone);
    RUN_TEST(anAltProfileIsTheSameController);
    RUN_TEST(theButtonsAreCalledAsOnTheController);
    RUN_TEST(everyControlIsShownOnce);
    RUN_TEST(theFaceButtonsGoByPosition);
    RUN_TEST(anOlderFilesButtonsGoToItsProfile);
    RUN_TEST(onlyChangedButtonsAreKeptFromAnOlderFile);
    RUN_TEST(theOldKeyboardProfileBecomesTheXbox);
    RUN_TEST(goingBackIsOnTriangleOrB);
    RUN_TEST(everyMenuButtonIsAnotherOne);
    RUN_TEST(theProfilesGoRound);
    RUN_TEST(theListIsInTheOrderOfTheEnum);
    RUN_TEST(noDefaultIsUsedTwice);
    RUN_TEST(anInputInUseSwapsPlaces);
    RUN_TEST(choosingTheSameInputChangesNothing);
    RUN_TEST(anInputCanBeTakenAway);
    RUN_TEST(theFileKeepsThem);
    RUN_TEST(anOldFileWithoutControlsGetsTheDefaults);
    RUN_TEST(anUnknownControlIsReported);
    return simple_test::finish();
}
