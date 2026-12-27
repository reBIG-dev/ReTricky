#include "setting_previews.h"

#include <array>
#include <charconv>
#include <cstdlib>
#include <optional>
#include <system_error>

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

namespace {

std::optional<int> wholeNumber(std::string_view text) {
    int number = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    const bool all = error == std::errc() && end == text.data() + text.size();
    return all ? std::optional(number) : std::nullopt;
}

} // namespace

const SettingPreview* previewFor(std::string_view setting, std::string_view choice) {
    const std::optional<int> percent = wholeNumber(choice);
    const SettingPreview* closest = nullptr;
    int smallestGap = 0;
    for (const SettingPreview& preview : kPreviews) {
        if (preview.setting != setting) {
            continue;
        }
        if (preview.choice == choice) {
            return &preview;
        }

        const std::optional<int> pictured = wholeNumber(preview.choice);
        if (percent && pictured) {
            const int gap = std::abs(*percent - *pictured);
            if (closest == nullptr || gap < smallestGap) {
                closest = &preview;
                smallestGap = gap;
            }
        }
    }
    return closest;
}

} // namespace retricky::launcher
