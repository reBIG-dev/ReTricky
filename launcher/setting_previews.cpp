#include "setting_previews.h"

#include <algorithm>
#include <array>

namespace retricky::launcher {

namespace {

// On a 32:9 screen the whole screen is 32:9, so those two share a picture.
constexpr std::array kPreviews = {
    SettingPreview{"Race HUD Shape", "4:3", "race-hud-4x3.png", "4:3 race HUD on a 32:9 screen"},
    SettingPreview{"Race HUD Shape", "16:10", "race-hud-16x10.png",
                   "16:10 race HUD on a 32:9 screen"},
    SettingPreview{"Race HUD Shape", "16:9", "race-hud-16x9.png", "16:9 race HUD on a 32:9 screen"},
    SettingPreview{"Race HUD Shape", "21:9", "race-hud-21x9.png", "21:9 race HUD on a 32:9 screen"},
    SettingPreview{"Race HUD Shape", "32:9", "race-hud-32x9.png", "32:9 race HUD on a 32:9 screen"},
    SettingPreview{"Race HUD Shape", "full", "race-hud-32x9.png",
                   "Race HUD over the whole screen, here a 32:9 one"},
};

} // namespace

const SettingPreview* previewFor(std::string_view setting, std::string_view choice) {
    const auto found = std::ranges::find_if(kPreviews, [&](const SettingPreview& preview) {
        return preview.setting == setting && preview.choice == choice;
    });
    return found != kPreviews.end() ? &*found : nullptr;
}

} // namespace retricky::launcher
