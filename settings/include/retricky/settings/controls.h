// The Xbox controller's buttons and sticks, and what the player presses for
// each: a key on the keyboard and a button on a PC controller.
//
// What is pressed is kept by name, as written in the settings file, such as
// "Left Shift" or "leftshoulder". The names mean something to input/ only
// (retricky/input/input_names.h), which also has the texts shown for them.
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace retricky::settings {

// Everything on the Xbox controller that can be given another key or button.
// A stick is four of them, so keys and buttons can move it too.
enum class Control {
    kLeftStickUp,
    kLeftStickDown,
    kLeftStickLeft,
    kLeftStickRight,
    kA,
    kB,
    kX,
    kY,
    kWhite,
    kBlack,
    kLeftTrigger,
    kRightTrigger,
    kStart,
    kBack,
    kDpadUp,
    kDpadDown,
    kDpadLeft,
    kDpadRight,
    kRightStickUp,
    kRightStickDown,
    kRightStickLeft,
    kRightStickRight,
    kLeftStickClick,
    kRightStickClick,
};
inline constexpr std::size_t kControlCount = 24;

// What the player holds: every control has one input on each.
enum class Device { kKeyboard, kController };

struct ControlDescription {
    Control control;
    const char* settingName; // In the settings file, such as "left_trigger".
    const char* label;       // Such as "Left Trigger"; the face buttons as on the Xbox.
    const char* key;         // The default key; "" for none.
    // The default controller button, the same for every profile.
    const char* button;
};

// Every control, in the order of the enum and the settings file.
const std::array<ControlDescription, kControlCount>& describeControls();

const ControlDescription& describe(Control control);

// The controllers to choose from. The chosen one's buttons are shown, and each
// has bindings of its own.
struct ControllerProfile {
    const char* value; // In the settings file, such as "ps2".
    const char* label; // On the settings screens.
    // The value of the profile with the same controller. The "Alt" ones only
    // have other pictures: "gamecube_alt" is a "gamecube".
    const char* console;
    const char* icons; // The folder with its pictures, in assets/icons.
};
inline constexpr std::size_t kProfileCount = 7;
const std::array<ControllerProfile, kProfileCount>& controllerProfiles();

// A profile's place in that list; the first one's if there is no such profile.
std::size_t profileNumber(const std::string& value);

const char* profileLabel(const std::string& value);

// The profile whose controller this one has: itself, but "xbox" for "xbox_alt".
std::string consoleOf(const std::string& profile);

// The value of the profile this many steps further on, going round at the ends.
std::string profileAfter(const std::string& value, int steps);

// A control as the settings screens show it for a profile.
struct ShownControl {
    Control control;
    const char* name; // On that controller: A is "Cross" on the PS2's.
};

// Every control in the order of the settings screens: first the buttons, in
// the same order for every controller, then the D-pad and the sticks.
std::vector<ShownControl> shownControls(const std::string& profile);

// Which face button does what in the game's menus. The menus listen for the Xbox's:
// A selects, B goes back, X opens options, and Y is for a few other things. The
// player presses these instead.
struct MenuButtons {
    Control select = Control::kA;
    Control back = Control::kB;
    Control options = Control::kX;
    Control other = Control::kY;

    // The button to press where the game listens for one of the Xbox's face
    // buttons. Any other control stays the same.
    Control insteadOf(Control control) const;

    bool operator==(const MenuButtons&) const = default;
};

// Those of a profile's controller. Going back is on Triangle for the PS2's and on the
// button named B for the others; swapped, on Circle and on the button named Y.
MenuButtons menuButtons(const std::string& profile, bool backSwapped);

// The buttons that can change the camera in a race (see docs/game/camera-presets.md). The
// races use none of them, but for Y: that is the modifier for late tricks while it does not
// change the camera (docs/game/grabs.md).
inline constexpr std::array kCameraButtons = {Control::kY, Control::kB, Control::kLeftStickClick,
                                              Control::kRightStickClick};

// The one of those with this name in the settings file, or none for any other text.
std::optional<Control> cameraButtonNamed(const std::string& settingName);

// The input each control has on one device.
class Bindings {
  public:
    // The defaults. They go by position, so every controller plays the same: like
    // the PS2's, with white and black on the shoulder buttons.
    explicit Bindings(Device device);

    // The input's name; "" if the control has none.
    const std::string& operator[](Control control) const {
        return inputs_[static_cast<std::size_t>(control)];
    }

    // Gives a control an input; "" takes it away.
    void set(Control control, const std::string& input) {
        inputs_[static_cast<std::size_t>(control)] = input;
    }

    // Gives a control an input. If another control had it, that one gets this
    // control's old input, so one press never does two things by accident.
    void swapIn(Control control, const std::string& input);

    bool operator==(const Bindings&) const = default;

  private:
    std::array<std::string, kControlCount> inputs_;
};

} // namespace retricky::settings
