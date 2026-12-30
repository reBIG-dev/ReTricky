#include "retricky/settings/controls.h"

#include <algorithm>
#include <utility>

namespace retricky::settings {

const std::array<ControlDescription, kControlCount>& describeControls() {
    // The controller's defaults are laid out like an Xbox controller: the
    // face buttons by position, white on the left shoulder and black on the
    // right shoulder.
    static const std::array<ControlDescription, kControlCount> kControls = {{
        {Control::kLeftStickUp, "left_stick_up", "Left Stick Up", "Up", "-lefty"},
        {Control::kLeftStickDown, "left_stick_down", "Left Stick Down", "Down", "+lefty"},
        {Control::kLeftStickLeft, "left_stick_left", "Left Stick Left", "Left", "-leftx"},
        {Control::kLeftStickRight, "left_stick_right", "Left Stick Right", "Right", "+leftx"},
        {Control::kA, "a", "A", "Space", "a"},
        {Control::kB, "b", "B", "Escape", "b"},
        {Control::kX, "x", "X", "E", "x"},
        {Control::kY, "y", "Y", "R", "y"},
        {Control::kWhite, "white", "Left Bumper", "Q", "leftshoulder"},
        {Control::kBlack, "black", "Right Bumper", "F", "rightshoulder"},
        {Control::kLeftTrigger, "left_trigger", "Left Trigger", "Left Shift", "lefttrigger"},
        {Control::kRightTrigger, "right_trigger", "Right Trigger", "Left Ctrl", "righttrigger"},
        {Control::kStart, "start", "Start", "Return", "start"},
        {Control::kBack, "back", "Select", "Tab", "back"},
        {Control::kDpadUp, "dpad_up", "D-Pad Up", "", "dpup"},
        {Control::kDpadDown, "dpad_down", "D-Pad Down", "", "dpdown"},
        {Control::kDpadLeft, "dpad_left", "D-Pad Left", "", "dpleft"},
        {Control::kDpadRight, "dpad_right", "D-Pad Right", "", "dpright"},
        {Control::kRightStickUp, "right_stick_up", "Right Stick Up", "", "-righty"},
        {Control::kRightStickDown, "right_stick_down", "Right Stick Down", "", "+righty"},
        {Control::kRightStickLeft, "right_stick_left", "Right Stick Left", "", "-rightx"},
        {Control::kRightStickRight, "right_stick_right", "Right Stick Right", "", "+rightx"},
        {Control::kLeftStickClick, "left_stick_click", "Left Stick Click", "", "leftstick"},
        {Control::kRightStickClick, "right_stick_click", "Right Stick Click", "", "rightstick"},
    }};
    return kControls;
}

const ControlDescription& describe(Control control) {
    return describeControls()[static_cast<std::size_t>(control)];
}

const std::array<ControllerProfile, kProfileCount>& controllerProfiles() {
    static constexpr std::array<ControllerProfile, kProfileCount> kProfiles = {{
        {"xbox", "Xbox", "xbox", "xbox"},
        {"xbox_alt", "Xbox Alt", "xbox", "xboxOG_alt"},
        {"xbox360", "Xbox 360", "xbox360", "xbox360"},
        {"ps2", "PS2", "ps2", "ps2"},
        {"gamecube", "GC", "gamecube", "gamecubeOG"},
        {"gamecube_alt", "GC Alt", "gamecube", "gamecubeALT"},
        {"switch", "Switch", "switch", "switch"},
    }};
    return kProfiles;
}

std::size_t profileNumber(const std::string& value) {
    const auto& profiles = controllerProfiles();
    const auto found =
        std::find_if(profiles.begin(), profiles.end(),
                     [&value](const ControllerProfile& profile) { return value == profile.value; });
    return found == profiles.end() ? 0 : static_cast<std::size_t>(found - profiles.begin());
}

const char* profileLabel(const std::string& value) {
    return controllerProfiles()[profileNumber(value)].label;
}

std::string consoleOf(const std::string& profile) {
    return controllerProfiles()[profileNumber(profile)].console;
}

std::string profileAfter(const std::string& value, int steps) {
    const int count = static_cast<int>(kProfileCount);
    const int place = ((static_cast<int>(profileNumber(value)) + steps) % count + count) % count;
    return controllerProfiles()[static_cast<std::size_t>(place)].value;
}

std::vector<ShownControl> shownControls(const std::string& profile) {
    std::vector<ShownControl> shown;
    for (const Control control : {Control::kA,
                                  Control::kB,
                                  Control::kX,
                                  Control::kY,
                                  Control::kWhite,
                                  Control::kBlack,
                                  Control::kLeftTrigger,
                                  Control::kRightTrigger,
                                  Control::kStart,
                                  Control::kBack,
                                  Control::kDpadUp,
                                  Control::kDpadDown,
                                  Control::kDpadLeft,
                                  Control::kDpadRight,
                                  Control::kLeftStickUp,
                                  Control::kLeftStickDown,
                                  Control::kLeftStickLeft,
                                  Control::kLeftStickRight,
                                  Control::kRightStickUp,
                                  Control::kRightStickDown,
                                  Control::kRightStickLeft,
                                  Control::kRightStickRight,
                                  Control::kLeftStickClick,
                                  Control::kRightStickClick}) {
        shown.push_back({control, describe(control).label});
    }

    const auto row = [&shown](Control control) {
        return std::find_if(shown.begin(), shown.end(), [control](const ShownControl& candidate) {
            return candidate.control == control;
        });
    };

    const auto name = [&row](Control control, const char* text) { row(control)->name = text; };

    // The four face buttons go by position: the lowest one is A on the Xbox's.
    const std::string console = consoleOf(profile);
    if (console == "ps2") {
        name(Control::kA, "Cross");
        name(Control::kB, "Circle");
        name(Control::kX, "Square");
        name(Control::kY, "Triangle");
    } else if (console == "gamecube") {
        // Its B is where the others have X, and its X where they have B.
        std::iter_swap(row(Control::kB), row(Control::kX));
        name(Control::kX, "B");
        name(Control::kB, "X");
        name(Control::kRightStickUp, "C-Stick Up");
        name(Control::kRightStickDown, "C-Stick Down");
        name(Control::kRightStickLeft, "C-Stick Left");
        name(Control::kRightStickRight, "C-Stick Right");
    } else if (console == "switch") {
        // Its letters are the other way round.
        std::iter_swap(row(Control::kA), row(Control::kB));
        std::iter_swap(row(Control::kX), row(Control::kY));
        name(Control::kB, "A");
        name(Control::kA, "B");
        name(Control::kY, "X");
        name(Control::kX, "Y");
    }

    return shown;
}

Control MenuButtons::insteadOf(Control control) const {
    switch (control) {
    case Control::kA:
        return select;
    case Control::kB:
        return back;
    case Control::kX:
        return options;
    case Control::kY:
        return other;
    default:
        return control;
    }
}

MenuButtons menuButtons(const std::string& profile, bool backSwapped) {
    // As everywhere, a control is a place on the controller, named after the Xbox's.
    const std::string console = consoleOf(profile);
    MenuButtons buttons;
    Control swapsWith = Control::kY; // The button to go back with when swapped.
    if (console == "ps2") {
        buttons.back = Control::kY; // Triangle
        buttons.other = Control::kB;
        swapsWith = Control::kB; // Circle
    } else if (console == "gamecube") {
        // B is on the left, where the options would be. They go to X, on the right.
        buttons.back = Control::kX;
        buttons.options = Control::kB;
    } else if (console == "switch") {
        // B is the lowest one. As in Nintendo's own menus, A on the right selects.
        buttons.select = Control::kB;
        buttons.back = Control::kA;
        swapsWith = Control::kX; // Y
    }

    if (backSwapped) {
        for (Control* button : {&buttons.options, &buttons.other}) {
            if (*button == swapsWith) {
                std::swap(buttons.back, *button);
                break;
            }
        }
    }

    return buttons;
}

std::optional<Control> cameraButtonNamed(const std::string& settingName) {
    for (const Control control : kCameraButtons) {
        if (settingName == describe(control).settingName) {
            return control;
        }
    }
    return std::nullopt;
}

Bindings::Bindings(Device device) {
    for (const ControlDescription& control : describeControls()) {
        set(control.control, device == Device::kKeyboard ? control.key : control.button);
    }
}

void Bindings::swapIn(Control control, const std::string& input) {
    const std::string before = (*this)[control];
    if (!input.empty()) {
        for (const ControlDescription& other : describeControls()) {
            if ((*this)[other.control] == input) {
                set(other.control, before);
            }
        }
    }
    set(control, input);
}

} // namespace retricky::settings
