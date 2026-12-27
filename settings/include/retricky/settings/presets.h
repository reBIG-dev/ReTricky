// The player's presets: whole sets of settings, controls too, kept beside the
// settings file to go back to later. The launcher and the menu in the game (F1)
// share them. See docs/game/settings-menu.md.
#pragma once

#include "retricky/settings/game_settings.h"

#include <array>
#include <filesystem>
#include <optional>
#include <string>

namespace retricky::settings {

inline constexpr int kPresetCount = 3;

class Presets {
  public:
    // Reads the presets that belong to a settings file.
    explicit Presets(const std::filesystem::path& settingsFile);

    // Reads them again: the game or the launcher may have changed them.
    void readAgain();

    // Presets count from 0. Nothing if none was saved there.
    const std::optional<GameSettings>& operator[](int preset) const {
        return presets_[static_cast<std::size_t>(preset)];
    }

    // Keeps these settings as a preset, in place of what was there. Returns
    // false if its file could not be written.
    bool save(int preset, const GameSettings& settings);

    // Takes a preset's file away, so that it is empty again. Returns false if
    // that did not work; the preset then stays.
    bool remove(int preset);

    // Whether saving these settings would lose a preset that differs from them.
    bool wouldReplace(int preset, const GameSettings& settings) const;

    // The preset's state for its row: "Empty", "In use" if these settings are
    // the same, or else "Saved".
    std::string stateOf(int preset, const GameSettings& settings) const;

    // Where a preset is: presets/preset-1.toml for the first one.
    std::filesystem::path pathOf(int preset) const;

  private:
    std::filesystem::path folder_;
    std::array<std::optional<GameSettings>, kPresetCount> presets_;
};

// Such as "Preset 1" for the first one.
std::string presetName(int preset);

} // namespace retricky::settings
