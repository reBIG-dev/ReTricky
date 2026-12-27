#include "retricky/input/input_names.h"

#include <algorithm>
#include <array>
#include <vector>

namespace retricky::input {

namespace {

struct Label {
    const char* name;
    const char* text;
};

// L1 to R3 are the names on PlayStation controllers.
constexpr std::array kPadLabels = {
    Label{"a", "A"},
    Label{"b", "B"},
    Label{"x", "X"},
    Label{"y", "Y"},
    Label{"back", "Select"},
    Label{"guide", "Guide"},
    Label{"start", "Start"},
    Label{"leftstick", "Left Stick Click"},
    Label{"rightstick", "Right Stick Click"},
    Label{"leftshoulder", "Left Bumper (L1)"},
    Label{"rightshoulder", "Right Bumper (R1)"},
    Label{"lefttrigger", "Left Trigger (L2)"},
    Label{"righttrigger", "Right Trigger (R2)"},
    Label{"dpup", "D-Pad Up"},
    Label{"dpdown", "D-Pad Down"},
    Label{"dpleft", "D-Pad Left"},
    Label{"dpright", "D-Pad Right"},
    Label{"-lefty", "Left Stick Up"},
    Label{"+lefty", "Left Stick Down"},
    Label{"-leftx", "Left Stick Left"},
    Label{"+leftx", "Left Stick Right"},
    Label{"-righty", "Right Stick Up"},
    Label{"+righty", "Right Stick Down"},
    Label{"-rightx", "Right Stick Left"},
    Label{"+rightx", "Right Stick Right"},
    Label{"paddle1", "Paddle 1"},
    Label{"paddle2", "Paddle 2"},
    Label{"paddle3", "Paddle 3"},
    Label{"paddle4", "Paddle 4"},
    Label{"touchpad", "Touchpad"},
    Label{"misc1", "Extra Button 1"},
    Label{"misc2", "Extra Button 2"},
    Label{"misc3", "Extra Button 3"},
    Label{"misc4", "Extra Button 4"},
    Label{"misc5", "Extra Button 5"},
    Label{"misc6", "Extra Button 6"},
};

// What the buttons are called on the controller of a profile, where that is
// not the text above.
struct ProfileLabels {
    const char* profile;
    std::vector<Label> labels;
};
const std::vector<ProfileLabels>& profileLabels() {
    static const std::vector<ProfileLabels> kLabels = {
        {"xbox360",
         {{"leftshoulder", "Left Bumper (LB)"},
          {"rightshoulder", "Right Bumper (RB)"},
          {"lefttrigger", "Left Trigger (LT)"},
          {"righttrigger", "Right Trigger (RT)"}}},
        {"ps2",
         {{"a", "Cross"},
          {"b", "Circle"},
          {"x", "Square"},
          {"y", "Triangle"},
          {"leftshoulder", "L1"},
          {"rightshoulder", "R1"},
          {"lefttrigger", "L2"},
          {"righttrigger", "R2"},
          {"leftstick", "L3"},
          {"rightstick", "R3"}}},
        {"gamecube",
         {{"b", "X"},
          {"x", "B"},
          {"rightshoulder", "Z"},
          {"lefttrigger", "L"},
          {"righttrigger", "R"},
          {"-righty", "C-Stick Up"},
          {"+righty", "C-Stick Down"},
          {"-rightx", "C-Stick Left"},
          {"+rightx", "C-Stick Right"}}},
        {"switch",
         {{"a", "B"},
          {"b", "A"},
          {"x", "Y"},
          {"y", "X"},
          {"leftshoulder", "L"},
          {"rightshoulder", "R"},
          {"lefttrigger", "ZL"},
          {"righttrigger", "ZR"}}},
    };

    return kLabels;
}

std::string keyLabel(const std::string& name) {
    const std::optional<SDL_Scancode> key = keyFromName(name);
    if (!key) {
        return name;
    }
    if (*key == SDL_SCANCODE_RETURN) {
        return "Enter";
    }
    const std::string onThisLayout =
        SDL_GetKeyName(SDL_GetKeyFromScancode(*key, SDL_KMOD_NONE, false));
    return onThisLayout.empty() ? name : onThisLayout;
}

} // namespace

std::string keyName(SDL_Scancode key) {
    return SDL_GetScancodeName(key);
}

std::optional<SDL_Scancode> keyFromName(const std::string& name) {
    const SDL_Scancode key = SDL_GetScancodeFromName(name.c_str());
    if (key == SDL_SCANCODE_UNKNOWN) {
        return std::nullopt;
    }
    return key;
}

std::string padInputName(const PadInput& input) {
    const char* name = input.isButton() ? SDL_GetGamepadStringForButton(input.button)
                                        : SDL_GetGamepadStringForAxis(input.axis);
    if (name == nullptr) {
        return "";
    }
    if (input.isStick()) {
        return std::string(input.direction < 0 ? "-" : "+") + name;
    }
    return name;
}

std::optional<PadInput> padInputFromName(const std::string& name) {
    PadInput input;
    const bool hasDirection = !name.empty() && (name[0] == '-' || name[0] == '+');
    if (hasDirection) {
        input.direction = name[0] == '-' ? -1 : 1;
    } else {
        input.button = SDL_GetGamepadButtonFromString(name.c_str());

        if (input.isButton()) {
            return input;
        }
    }

    input.axis = SDL_GetGamepadAxisFromString(name.c_str());

    // A stick needs a direction, and nothing else has one.
    if (input.axis == SDL_GAMEPAD_AXIS_INVALID || input.isTrigger() == hasDirection) {
        return std::nullopt;
    }

    return input;
}

std::string inputLabel(settings::Device device, const std::string& name) {
    if (name.empty()) {
        return "-";
    }
    if (device == settings::Device::kKeyboard) {
        return keyLabel(name);
    }
    const auto found = std::find_if(kPadLabels.begin(), kPadLabels.end(),
                                    [&name](const Label& label) { return name == label.name; });
    return found == kPadLabels.end() ? name : found->text;
}

std::string buttonLabel(const std::string& profile, const std::string& name) {
    const std::string console = settings::consoleOf(profile);
    for (const ProfileLabels& candidate : profileLabels()) {
        if (console != candidate.profile) {
            continue;
        }
        for (const Label& label : candidate.labels) {
            if (name == label.name) {
                return label.text;
            }
        }
    }
    return inputLabel(settings::Device::kController, name);
}

} // namespace retricky::input
