#include "retricky/settings/game_settings.h"

#include "simple_test.h"

#include <filesystem>
#include <string>

using retricky::settings::GameSettings;
using retricky::settings::ReadResult;

void theWrittenFileReadsBackTheSame() {
    GameSettings settings;
    settings.windowMode = "borderless";
    settings.renderScale = 200;
    settings.frameRate = 144;
    settings.steadyFrameRate = false;
    settings.verticalSync = false;
    settings.fieldOfView = 120;
    settings.hudSize = 80;
    settings.aspect = "32:9";
    settings.hudAspect = "full";
    settings.raceHud = false;
    settings.hudCountdown = false;
    settings.hudScore = false;
    settings.hudTimer = false;
    settings.newMenus = false;
    settings.sunGlare = "ps2";
    settings.titleArtwork = "my title.png";
    settings.swapMenuBack = true;
    settings.cameraButton = "right_stick_click";
    settings.showFrameRate = true;
    settings.skipIntroVideos = true;
    settings.discord = true;
    settings.cinematicBars = false;
    settings.sharperTextures = true;
    settings.drawDistance = "max";
    settings.showScreenEdge = true;
    settings.softShadows = true;
    settings.shadowSoftness = 75;
    settings.snowLook = "ps2";
    settings.weather = "ps2";
    settings.snowfall = "always";
    settings.lightmapSmoothing = true;
    settings.hdText = false;
    settings.texturePack = "Bl4ckH4nd's pack #2";
    settings.unlockEverything = true;
    settings.fullStats = true;
    settings.brokenStats = 150;
    settings.alwaysTricky = true;
    settings.alwaysBoost = true;
    settings.camera = "first";
    settings.cameraPreset = "my-cameras.toml";
    const ReadResult result = retricky::settings::gameSettingsFromText(settings.fileText());
    CHECK(result.messages.empty());
    CHECK(result.settings == settings);
}

// The races need every other button.
void onlySomeButtonsChangeTheCamera() {
    for (const char* button : {"a", "x", "back", "circle", ""}) {
        const ReadResult result = retricky::settings::gameSettingsFromText(
            "[game]\ncamera_button = \"" + std::string(button) + "\"\n");
        CHECK_EQUAL(result.settings.cameraButton, std::string("none"));
        CHECK_EQUAL(result.messages.size(), std::size_t{1});
    }
}

// It was once only on or off, and later started at 40 points.
void brokenStatsFromAnOlderFile() {
    const auto read = [](const std::string& value) {
        return retricky::settings::gameSettingsFromText("[game]\nbroken_stats = " + value + "\n");
    };
    CHECK_EQUAL(read("true").settings.brokenStats, 65);
    CHECK(read("true").messages.empty());
    CHECK_EQUAL(read("false").settings.brokenStats, 0);
    CHECK(read("false").messages.empty());
    CHECK_EQUAL(read("30").settings.brokenStats, 0);
    CHECK(!read("30").messages.empty());

    CHECK_EQUAL(read("40").settings.brokenStats, 65);
    CHECK_EQUAL(read("60").settings.brokenStats, 65);
    CHECK(read("60").messages.empty());
    CHECK_EQUAL(read("200").settings.brokenStats, 200);
    CHECK_EQUAL(read("500").settings.brokenStats, 500);
    CHECK_EQUAL(read("505").settings.brokenStats, 0);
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
                                                 "frame_rate = 20\n"
                                                 "vsync = maybe\n"
                                                 "field_of_view = 99.5\n"
                                                 "hud_size = \"large\"\n"
                                                 "aspect = \"wide\"\n"
                                                 "hud_aspect = \"0:9\"\n"
                                                 "menus = \"big\"\n"
                                                 "sun_glare = flase\n"
                                                 "draw_distance = \"far away\"\n"
                                                 "shadow_softness = 101\n"
                                                 "snow_look = \"soft\"\n"
                                                 "snowfall = \"often\"\n"
                                                 "texture_pack = \"../elsewhere\"\n"
                                                 "[game]\n"
                                                 "camera = \"side\"\n"
                                                 "camera_preset = \"../elsewhere.toml\"\n"
                                                 "[extra]\n"
                                                 "thing = 1\n");
    CHECK(result.settings == GameSettings{});
    CHECK_EQUAL(result.messages.size(), std::size_t{18});
}

void filesInModsAreNamedByTheirPlace() {
    using retricky::settings::isFileInMods;
    CHECK(isFileInMods("mine.toml") && isFileInMods("my-mod/camera/mine.toml"));
    for (const char* wrong : {"", "/", "/mine.toml", "mod/", "mod//mine.toml",
                              "mod/../../mine.toml", "..", "C:/mine.toml", "mod\\mine.toml"}) {
        CHECK(!isFileInMods(wrong));
    }
}

void aFrameRateOf0IsNoLimit() {
    const ReadResult result =
        retricky::settings::gameSettingsFromText("[display]\nframe_rate = 0\n");
    CHECK(result.messages.empty());
    CHECK_EQUAL(result.settings.frameRate, retricky::settings::kUnlimitedFrameRate);
}

void anOldLargeRenderScaleBecomesTheMostAllowed() {
    const ReadResult result =
        retricky::settings::gameSettingsFromText("[display]\nrender_scale = 400\n");
    CHECK(result.messages.empty());
    CHECK_EQUAL(result.settings.renderScale, retricky::settings::kHighestRenderScale);
}

void settingsFromBeforeAreStillRead() {
    const ReadResult off = retricky::settings::gameSettingsFromText(
        "[display]\nsun_glare = false\nsmooth_edges = false\n");
    CHECK(off.messages.empty());
    CHECK_EQUAL(off.settings.sunGlare, std::string("off"));
    const ReadResult on = retricky::settings::gameSettingsFromText("[display]\nsun_glare = true\n");
    CHECK(on.messages.empty());
    CHECK_EQUAL(on.settings.sunGlare, std::string("xbox"));
}

// The title screen's artwork was once on or off, the menus' pictures and letters had one
// setting together, and there was only one texture pack.
void pictureSettingsFromBeforeAreStillRead() {
    const ReadResult off = retricky::settings::gameSettingsFromText(
        "[display]\ntitle_filler = false\nhd_hud = false\nhd_menus = false\nhd_textures = true\n");
    CHECK(off.messages.empty());
    CHECK_EQUAL(off.settings.titleArtwork, std::string("off"));
    CHECK(off.settings.newMenus);
    CHECK(!off.settings.hdText);
    CHECK_EQUAL(off.settings.texturePack, std::string());

    // Original menus, as this row was called.
    const ReadResult original =
        retricky::settings::gameSettingsFromText("[display]\nmenus = \"full\"\n");
    CHECK(original.messages.empty());
    CHECK(!original.settings.newMenus);

    const ReadResult on =
        retricky::settings::gameSettingsFromText("[display]\ntitle_filler = true\nhd_hud = true\n");
    CHECK(on.settings == GameSettings{});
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

void foldersArePartOfTheGamesOwn() {
    using retricky::settings::Folder;
    using retricky::settings::folderPath;
    const std::filesystem::path game = "ReTricky";
    const std::filesystem::path userData = game / "user-data";
    CHECK(folderPath(Folder::kScreenshots, userData) == userData / "screenshots");
    // The game keeps its saves here: its drive U:.
    CHECK(folderPath(Folder::kSavedGames, userData) ==
          userData / "harddisk" / "partition1" / "UDATA" / "45410004");
    CHECK(folderPath(Folder::kLogs, userData) == game / "logs");
}

int main() {
    RUN_TEST(theWrittenFileReadsBackTheSame);
    RUN_TEST(onlySomeButtonsChangeTheCamera);
    RUN_TEST(brokenStatsFromAnOlderFile);
    RUN_TEST(theDefaultFileHasNoMistakes);
    RUN_TEST(mistakesKeepTheDefaults);
    RUN_TEST(filesInModsAreNamedByTheirPlace);
    RUN_TEST(aFrameRateOf0IsNoLimit);
    RUN_TEST(anOldLargeRenderScaleBecomesTheMostAllowed);
    RUN_TEST(settingsFromBeforeAreStillRead);
    RUN_TEST(pictureSettingsFromBeforeAreStillRead);
    RUN_TEST(shapesAreRead);
    RUN_TEST(writesAndReadsAFile);
    RUN_TEST(foldersArePartOfTheGamesOwn);
    return simple_test::finish();
}
