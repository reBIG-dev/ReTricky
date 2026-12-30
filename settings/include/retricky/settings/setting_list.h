// Every setting a player can change, with its name, its choices and a line that
// explains it. The launcher's settings screen and the menu in the game (F1)
// both show this list, so they always offer the same.
#pragma once

#include "retricky/settings/game_settings.h"
#include "retricky/settings/players_files.h"

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace retricky::settings {

// The tabs the settings are sorted into, in the order they are shown. Presets
// has no settings of its own: see presets.h.
struct Tab {
    const char* name; // As in Setting::tab.
    const char* label;
};
inline constexpr std::array kTabs = {Tab{"display", "Display"},   Tab{"graphics", "Graphics"},
                                     Tab{"gameplay", "Gameplay"}, Tab{"controls", "Controls"},
                                     Tab{"misc", "Misc"},         Tab{"presets", "Presets"}};

// One choice for a setting: what the settings file holds, and what is shown.
struct Choice {
    std::string value;
    std::string label;

    // For a button that has another name on each controller: its name on the player's is
    // shown in place of the label.
    std::optional<Control> button = std::nullopt;
};

struct Setting {
    std::string tab;  // Its name in kTabs.
    std::string name; // Shown on the setting's row.
    std::string note; // Explains it.
    std::vector<Choice> choices;
    std::function<std::string(const GameSettings&)> read;
    std::function<void(GameSettings&, const std::string&)> write;
    bool slider = false;       // Shown as a slider instead of arrows.
    bool experimental = false; // Marked "(Experimental)" after the name.

    // Whether the setting does anything with these values. While it does not,
    // it is shown greyed out and cannot be changed. Not set: it always does.
    std::function<bool(const GameSettings&)> matters = nullptr;

    // The heading the setting is shown under, together with those next to it
    // that have the same one. Empty: none.
    std::string heading = "";

    // The button the setting is about, if any: its picture is shown beside the value.
    // Not set: never one.
    std::function<std::optional<Control>(const GameSettings&)> button = nullptr;

    // Not a setting, but a button that opens this folder. Its only choice is the button's text.
    std::optional<Folder> folder = std::nullopt;

    bool canBeChanged(const GameSettings& values) const {
        return !matters || matters(values);
    }
};

// What to show for a choice: a button's name depends on the controller.
std::string labelOf(const Choice& choice, const GameSettings& values);

// Whether a heading goes above this setting, shown right after previous (null
// for the first one).
inline bool startsHeading(const Setting& setting, const Setting* previous) {
    return !setting.heading.empty() &&
           (previous == nullptr || previous->heading != setting.heading);
}

// The settings in the order they are shown. files: what the player has there to choose
// from (see findPlayersFiles).
std::vector<Setting> describeSettings(const PlayersFiles& files);

} // namespace retricky::settings
