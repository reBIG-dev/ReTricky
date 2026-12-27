#include "retricky/settings/presets.h"

#include "simple_test.h"

#include <filesystem>
#include <string>

using retricky::settings::Control;
using retricky::settings::GameSettings;
using retricky::settings::kPresetCount;
using retricky::settings::Presets;

namespace {

// A new, empty user-data folder's settings file.
std::filesystem::path newSettingsFile() {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / "retricky_presets_test";
    std::filesystem::remove_all(folder);
    return retricky::settings::gameSettingsPath(folder / "user-data");
}

GameSettings wideSettings() {
    GameSettings settings;
    settings.aspect = "21:9";
    settings.renderScale = 150;
    settings.controllerProfile = "ps2";
    settings.keyboard.set(Control::kA, "K");
    settings.controller().set(Control::kB, "paddle1");
    return settings;
}

} // namespace

void allAreEmptyAtFirst() {
    const Presets presets(newSettingsFile());
    for (int preset = 0; preset < kPresetCount; ++preset) {
        CHECK(!presets[preset]);
        CHECK_EQUAL(presets.stateOf(preset, GameSettings{}), std::string("Empty"));
        CHECK(!presets.wouldReplace(preset, GameSettings{}));
    }
}

void aPresetKeepsEverySetting() {
    const std::filesystem::path file = newSettingsFile();
    Presets presets(file);
    CHECK(presets.save(1, wideSettings()));

    const Presets later(file);
    CHECK(!later[0]);
    CHECK(later[1] && *later[1] == wideSettings());
    CHECK(!later[2]);
    // The settings in use are another file.
    CHECK(!std::filesystem::exists(file));
}

void theStateGoesByTheSettingsInUse() {
    Presets presets(newSettingsFile());
    CHECK(presets.save(0, wideSettings()));
    CHECK_EQUAL(presets.stateOf(0, wideSettings()), std::string("In use"));
    CHECK_EQUAL(presets.stateOf(0, GameSettings{}), std::string("Saved"));
    CHECK(!presets.wouldReplace(0, wideSettings()));
    CHECK(presets.wouldReplace(0, GameSettings{}));
}

void presetsSavedElsewhereAreFound() {
    const std::filesystem::path file = newSettingsFile();
    Presets launcher(file);
    Presets game(file);
    CHECK(game.save(2, wideSettings()));
    CHECK(!launcher[2]);
    launcher.readAgain();
    CHECK(launcher[2] && *launcher[2] == wideSettings());
}

void aPresetThatCannotBeWrittenIsNotKept() {
    const std::filesystem::path file = newSettingsFile();
    Presets presets(file);
    // A folder where the preset's file should go.
    std::filesystem::create_directories(presets.pathOf(0) / "in the way");
    CHECK(!presets.save(0, wideSettings()));
    CHECK(!presets[0]);
}

void aRemovedPresetIsEmptyAgain() {
    const std::filesystem::path file = newSettingsFile();
    Presets presets(file);
    CHECK(presets.save(0, wideSettings()));
    CHECK(presets.save(1, wideSettings()));
    CHECK(presets.remove(0));
    CHECK(!presets[0]);
    CHECK_EQUAL(presets.stateOf(0, wideSettings()), std::string("Empty"));

    const Presets later(file);
    CHECK(!later[0]);
    CHECK(later[1] && *later[1] == wideSettings());
}

void aPresetThatCannotBeRemovedStays() {
    Presets presets(newSettingsFile());
    CHECK(presets.save(0, wideSettings()));
    // A folder with something in it, in place of the preset's file.
    std::filesystem::remove(presets.pathOf(0));
    std::filesystem::create_directories(presets.pathOf(0) / "in the way");
    CHECK(!presets.remove(0));
    CHECK(presets[0].has_value());
}

int main() {
    RUN_TEST(allAreEmptyAtFirst);
    RUN_TEST(aPresetKeepsEverySetting);
    RUN_TEST(theStateGoesByTheSettingsInUse);
    RUN_TEST(presetsSavedElsewhereAreFound);
    RUN_TEST(aPresetThatCannotBeWrittenIsNotKept);
    RUN_TEST(aRemovedPresetIsEmptyAgain);
    RUN_TEST(aPresetThatCannotBeRemovedStays);
    std::filesystem::remove_all(std::filesystem::temp_directory_path() / "retricky_presets_test");
    return simple_test::finish();
}
