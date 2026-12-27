// The pictures the settings screen shows of what a choice looks like in the game.
#pragma once

#include <span>
#include <string_view>

namespace retricky::launcher {

struct SettingPreview {
    std::string_view setting; // Its name in setting_list.cpp.
    std::string_view choice;  // The choice's value there.
    std::string_view picture; // A file in assets/previews.
    std::string_view caption; // Shown below the picture.
};

// All of them.
std::span<const SettingPreview> settingPreviews();

// The preview for a choice of a setting, or null if it has none. A slider has pictures of
// a few of its percentages only, and shows the closest one.
const SettingPreview* previewFor(std::string_view setting, std::string_view choice);

} // namespace retricky::launcher
