#include "setting_previews.h"

#include <array>
#include <charconv>
#include <cstdlib>
#include <optional>
#include <system_error>

namespace retricky::launcher {

namespace {

// On a 32:9 screen the whole screen is 32:9, so those two share a picture. Some of the
// others are close-ups, as the difference is too small to see in a whole picture.
constexpr std::array kPreviews = {
    SettingPreview{"Race HUD Shape", "4:3", "race-hud-4x3.png", "4:3 race HUD on a 32:9 screen"},
    SettingPreview{"Race HUD Shape", "16:10", "race-hud-16x10.png",
                   "16:10 race HUD on a 32:9 screen"},
    SettingPreview{"Race HUD Shape", "16:9", "race-hud-16x9.png", "16:9 race HUD on a 32:9 screen"},
    SettingPreview{"Race HUD Shape", "21:9", "race-hud-21x9.png", "21:9 race HUD on a 32:9 screen"},
    SettingPreview{"Race HUD Shape", "32:9", "race-hud-32x9.png", "32:9 race HUD on a 32:9 screen"},
    SettingPreview{"Race HUD Shape", "full", "race-hud-32x9.png",
                   "Race HUD over the whole screen, here a 32:9 one"},
    SettingPreview{"Menus", "off", "menus-original.png", "The original menus"},
    SettingPreview{"Menus", "on", "menus-retricky.png", "ReTricky's menus"},
    SettingPreview{"Text", "off", "text-original.png", "The original letters, up close"},
    SettingPreview{"Text", "on", "text-retricky.png", "ReTricky's letters, up close"},
    SettingPreview{"Sun Glare", "xbox", "sun-glare-xbox.png", "Xbox sun glare"},
    SettingPreview{"Sun Glare", "ps2", "sun-glare-ps2.png", "PS2 sun glare"},
    SettingPreview{"Sun Glare", "off", "sun-glare-off.png", "No sun glare"},
    SettingPreview{"Snow Look", "xbox", "snow-look-xbox.png", "Xbox snow"},
    SettingPreview{"Snow Look", "ps2", "snow-look-ps2.png", "PS2 snow"},
    SettingPreview{"Weather", "xbox", "weather-xbox.png", "Xbox weather, while it snows"},
    SettingPreview{"Weather", "ps2", "weather-ps2.png", "PS2 weather, while it snows"},
    SettingPreview{"Sharper Textures", "off", "sharper-textures-off.png",
                   "The Xbox's own filtering, up close"},
    SettingPreview{"Sharper Textures", "on", "sharper-textures-on.png",
                   "Sharper textures, up close"},
    SettingPreview{"Soft Shadows", "off", "shadows-hard.png", "Hard shadows, up close"},
    SettingPreview{"Soft Shadows", "on", "shadows-soft-50.png", "Soft shadows, up close"},
    SettingPreview{"Shadow Softness", "0", "shadows-soft-0.png", "Shadow softness 0%, up close"},
    SettingPreview{"Shadow Softness", "25", "shadows-soft-25.png", "Shadow softness 25%, up close"},
    SettingPreview{"Shadow Softness", "50", "shadows-soft-50.png", "Shadow softness 50%, up close"},
    SettingPreview{"Shadow Softness", "75", "shadows-soft-75.png", "Shadow softness 75%, up close"},
    SettingPreview{"Shadow Softness", "100", "shadows-soft-100.png",
                   "Shadow softness 100%, up close"},
    SettingPreview{"Draw Distance", "original", "draw-distance-original.png",
                   "Original draw distance, far away and up close"},
    SettingPreview{"Draw Distance", "far", "draw-distance-far.png",
                   "Far: buildings and trees the original leaves out"},
    SettingPreview{"Draw Distance", "max", "draw-distance-far.png",
                   "Max: it looks the same as Far here"},
    SettingPreview{"Render Quality", "75", "render-quality-75.png", "Render quality 75%, up close"},
    SettingPreview{"Render Quality", "100", "render-quality-100.png",
                   "Render quality 100%, up close"},
    SettingPreview{"Render Quality", "125", "render-quality-125.png",
                   "Render quality 125%, up close"},
    SettingPreview{"Render Quality", "150", "render-quality-150.png",
                   "Render quality 150%, up close"},
    SettingPreview{"Render Quality", "175", "render-quality-175.png",
                   "Render quality 175%, up close"},
    SettingPreview{"Render Quality", "200", "render-quality-200.png",
                   "Render quality 200%, up close"},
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

std::span<const SettingPreview> settingPreviews() {
    return kPreviews;
}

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
