#include "retricky/settings/presets.h"

#include <system_error>

namespace retricky::settings {

Presets::Presets(const std::filesystem::path& settingsFile)
    : folder_(settingsFile.parent_path() / "presets") {
    readAgain();
}

void Presets::readAgain() {
    for (int preset = 0; preset < kPresetCount; ++preset) {
        const ReadResult result = readGameSettings(pathOf(preset));
        presets_[static_cast<std::size_t>(preset)] =
            result.fileFound ? std::optional(result.settings) : std::nullopt;
    }
}

bool Presets::save(int preset, const GameSettings& settings) {
    if (!writeGameSettings(settings, pathOf(preset))) {
        return false;
    }
    presets_[static_cast<std::size_t>(preset)] = settings;
    return true;
}

bool Presets::remove(int preset) {
    std::error_code error;
    std::filesystem::remove(pathOf(preset), error);
    if (error) {
        return false;
    }
    presets_[static_cast<std::size_t>(preset)].reset();
    return true;
}

bool Presets::wouldReplace(int preset, const GameSettings& settings) const {
    const std::optional<GameSettings>& saved = (*this)[preset];
    return saved && !(*saved == settings);
}

std::string Presets::stateOf(int preset, const GameSettings& settings) const {
    const std::optional<GameSettings>& saved = (*this)[preset];
    if (!saved) {
        return "Empty";
    }
    return *saved == settings ? "In use" : "Saved";
}

std::filesystem::path Presets::pathOf(int preset) const {
    return folder_ / ("preset-" + std::to_string(preset + 1) + ".toml");
}

std::string presetName(int preset) {
    return "Preset " + std::to_string(preset + 1);
}

} // namespace retricky::settings
