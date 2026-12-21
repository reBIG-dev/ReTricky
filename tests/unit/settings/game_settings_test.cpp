#include "retricky/settings/game_settings.h"

#include "simple_test.h"

#include <filesystem>
#include <string>

using retricky::settings::GameSettings;
using retricky::settings::ReadResult;

void theWrittenFileReadsBackTheSame() {
    GameSettings settings;
    settings.windowMode = "borderless";
    settings.renderScale = 400;
    settings.fieldOfView = 120;
    settings.hudSize = 80;
    settings.aspect = "32:9";
    settings.hudAspect = "full";
    settings.menusLikeTv = false;
    settings.sunGlare = false;
    settings.sharperTextures = true;
    settings.drawDistance = "max";
    settings.showScreenEdge = true;
    settings.unlockEverything = true;
    const ReadResult result = retricky::settings::gameSettingsFromText(settings.fileText());
    CHECK(result.messages.empty());
    CHECK(result.settings == settings);
}

void theDefaultFileHasNoMistakes() {
    const ReadResult result = retricky::settings::gameSettingsFromText(GameSettings{}.fileText());
    CHECK(result.messages.empty());
    CHECK(result.settings == GameSettings{});
}

void mistakesKeepTheDefaults() {
    const ReadResult result =
        retricky::settings::gameSettingsFromText("[display]\n"
                                                 "window = \"big\"\n"
                                                 "render_scale = 500\n"
                                                 "field_of_view = 99.5\n"
                                                 "hud_size = \"large\"\n"
                                                 "aspect = \"wide\"\n"
                                                 "hud_aspect = \"0:9\"\n"
                                                 "menus = \"big\"\n"
                                                 "sun_glare = flase\n"
                                                 "draw_distance = \"far away\"\n"
                                                 "[extra]\n"
                                                 "thing = 1\n");
    CHECK(result.settings == GameSettings{});
    CHECK_EQUAL(result.messages.size(), std::size_t{10});
}

void shapesAreRead() {
    CHECK_EQUAL(retricky::settings::widthOverHeight("16:10").value_or(0), 1.6f);
    CHECK_EQUAL(retricky::settings::widthOverHeight("2.4:1").value_or(0), 2.4f);
    CHECK(!retricky::settings::widthOverHeight("16x9").has_value());
    CHECK(!retricky::settings::widthOverHeight("16:").has_value());
    CHECK(!retricky::settings::widthOverHeight("-4:3").has_value());
    CHECK(!retricky::settings::widthOverHeight("nan:3").has_value());
}

void writesAndReadsAFile() {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / "retricky_game_settings_test";
    std::filesystem::remove_all(folder);
    const std::filesystem::path path = retricky::settings::gameSettingsPath(folder / "user-data");

    CHECK(!retricky::settings::readGameSettings(path).fileFound);
    GameSettings settings;
    settings.aspect = "21:9";
    CHECK(retricky::settings::writeGameSettings(settings, path));
    settings.aspect = "16:9";
    CHECK(retricky::settings::writeGameSettings(settings, path));
    const ReadResult result = retricky::settings::readGameSettings(path);
    CHECK(result.fileFound);
    CHECK_EQUAL(result.settings.aspect, std::string("16:9"));
    std::filesystem::remove_all(folder);
}

int main() {
    RUN_TEST(theWrittenFileReadsBackTheSame);
    RUN_TEST(theDefaultFileHasNoMistakes);
    RUN_TEST(mistakesKeepTheDefaults);
    RUN_TEST(shapesAreRead);
    RUN_TEST(writesAndReadsAFile);
    return simple_test::finish();
}
