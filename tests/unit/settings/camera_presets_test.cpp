#include "retricky/settings/camera_presets.h"

#include "simple_test.h"

#include <filesystem>
#include <fstream>
#include <string>

using retricky::settings::cameraPresetFromText;
using retricky::settings::CameraPresetResult;
using retricky::settings::GameCamera;
using retricky::settings::PresetCamera;

namespace {

const std::string kNamed = "[preset]\nname = \"Mine\"\n";

// What is wrong with a preset that has one camera, with these lines in it.
std::string problemWith(const std::string& lines) {
    const CameraPresetResult result =
        cameraPresetFromText(kNamed + "[camera1]\nname = \"One\"\n" + lines + "\n");
    CHECK_EQUAL(result.preset.has_value(), result.problem.empty());
    return result.problem;
}

void aPresetIsRead() {
    const CameraPresetResult result = cameraPresetFromText("\xEF\xBB\xBF# Mine\r\n"
                                                           "[preset]\r\n"
                                                           "name = \"My cameras\"\r\n"
                                                           "author = \"Someone\"\r\n"
                                                           "[camera_low]\r\n"
                                                           "name = \"Low Cam\"\r\n"
                                                           "start_from = \"far\"\r\n"
                                                           "distance = 120\r\n"
                                                           "angle = -5.5\r\n"
                                                           "[camera2]\r\n"
                                                           "name = \"Same Cam\"\r\n");
    CHECK_EQUAL(result.problem, std::string());
    CHECK(result.preset.has_value());
    if (!result.preset) {
        return;
    }
    CHECK_EQUAL(result.preset->name, std::string("My cameras"));
    CHECK_EQUAL(result.preset->author, std::string("Someone"));
    CHECK_EQUAL(result.preset->cameras.size(), std::size_t{2});

    PresetCamera low;
    low.name = "Low Cam";
    low.startFrom = GameCamera::kFar;
    low.distance = 120.0f;
    low.angle = -5.5f;
    CHECK(result.preset->cameras[0] == low);

    PresetCamera same;
    same.name = "Same Cam";
    CHECK(result.preset->cameras[1] == same);
}

void thereCanBeManyCameras() {
    std::string text = kNamed;
    for (int i = 0; i < 500; ++i) {
        text += "[camera" + std::to_string(i) + "]\nname = \"Cam " + std::to_string(i) + "\"\n";
    }
    const CameraPresetResult result = cameraPresetFromText(text);
    CHECK(result.preset.has_value());
    if (result.preset) {
        CHECK_EQUAL(result.preset->cameras.size(), std::size_t{500});
        CHECK_EQUAL(result.preset->cameras[499].name, std::string("Cam 499"));
    }
}

void numbersHaveToBeInRange() {
    CHECK_EQUAL(problemWith("distance = 30"), std::string());
    CHECK_EQUAL(problemWith("distance = 5000"), std::string());
    CHECK_EQUAL(problemWith("distance = 29"),
                std::string("camera1.distance should be a number from 30 to 5000"));
    CHECK(!problemWith("distance = 5001").empty());
    CHECK(!problemWith("distance = nan").empty());
    CHECK(!problemWith("distance = inf").empty());
    CHECK(!problemWith("distance = 1e999").empty());
    CHECK(!problemWith("distance = \"far\"").empty());
    CHECK(!problemWith("turn_smoothing = 0").empty());
    CHECK(!problemWith("aim_smoothing = -1").empty());
    CHECK(!problemWith("angle = 90").empty());
    CHECK(!problemWith("field_of_view = 180").empty());
    CHECK(!problemWith("start_from = \"side\"").empty());
}

void namesHaveToBeShort() {
    const std::string longest(20, 'a');
    CHECK(cameraPresetFromText(kNamed + "[camera1]\nname = \"" + longest + "\"\n")
              .preset.has_value());
    CHECK(!cameraPresetFromText(kNamed + "[camera1]\nname = \"" + longest + "a\"\n")
               .preset.has_value());

    // The game would take "%s" as a place to fill something in.
    for (const char* name : {"", "  ", "%s", "~1", "<b>", "\xC3\xA9"}) {
        const CameraPresetResult result =
            cameraPresetFromText(kNamed + "[camera1]\nname = \"" + name + "\"\n");
        CHECK(!result.preset.has_value());
        CHECK(!result.problem.empty());
    }
}

void aFileWithAMistakeIsRefused() {
    CHECK(!cameraPresetFromText("").preset.has_value());
    CHECK(!cameraPresetFromText(kNamed).preset.has_value());
    CHECK(!cameraPresetFromText("[camera1]\nname = \"One\"\n").preset.has_value());
    CHECK(!cameraPresetFromText(kNamed + "[camera1]\ndistance = 100\n").preset.has_value());
    CHECK(!cameraPresetFromText(kNamed + "[camera1\nname = \"One\"\n").preset.has_value());
    CHECK(!cameraPresetFromText(std::string(1000, '\0')).preset.has_value());
}

void theFilesThatComeWithReTrickyWork() {
    const std::filesystem::path folder = RETRICKY_CAMERA_PRESETS;
    const auto example = retricky::settings::readCameraPreset(folder / "example.toml");
    CHECK_EQUAL(example.problem, std::string());
    const auto first = retricky::settings::readCameraPreset(folder / "ssx-2000.toml");
    CHECK_EQUAL(first.problem, std::string());
    const auto own = retricky::settings::readCameraPreset(folder / "ssx-tricky.toml");
    CHECK_EQUAL(own.problem, std::string());
    CHECK(own.preset && own.preset->cameras.size() == retricky::settings::kGameCameras);
}

void onlyPresetsThatWorkAreListed() {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / "retricky-camera-presets-test";
    std::filesystem::remove_all(folder);
    CHECK(retricky::settings::cameraPresetsIn(folder).empty());

    std::filesystem::create_directories(folder);
    const std::string good = kNamed + "[camera1]\nname = \"One\"\n";
    std::ofstream(folder / "b.toml") << good;
    std::ofstream(folder / "a.TOML") << good;
    std::ofstream(folder / "broken.toml") << "distance = 1";
    std::ofstream(folder / "README.txt") << good;
    std::ofstream(folder / "large.toml") << good << std::string(1024 * 1024, '\n');

    const auto presets = retricky::settings::cameraPresetsIn(folder);
    CHECK_EQUAL(presets.size(), std::size_t{2});
    if (presets.size() == 2) {
        CHECK_EQUAL(presets[0].file, std::string("a.TOML"));
        CHECK_EQUAL(presets[1].file, std::string("b.toml"));
        CHECK_EQUAL(presets[1].name, std::string("Mine"));
    }
    std::filesystem::remove_all(folder);
}

void thePlayersPresetsComeBeforeReTrickys() {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / "retricky-own-camera-presets-test";
    std::filesystem::remove_all(folder);
    const std::filesystem::path own = folder / retricky::settings::kOwnCameraPresets;
    std::filesystem::create_directories(own);
    const std::string cameras = "[camera1]\nname = \"One\"\n";
    std::ofstream(own / "a.toml") << "[preset]\nname = \"Ours\"\n" << cameras;
    std::ofstream(own / "b.toml") << "[preset]\nname = \"Ours too\"\n" << cameras;
    std::ofstream(folder / "a.toml") << kNamed << cameras;

    const auto presets = retricky::settings::cameraPresetsIn(folder);
    CHECK_EQUAL(presets.size(), std::size_t{2});
    if (presets.size() == 2) {
        CHECK_EQUAL(presets[0].name, std::string("Mine"));
        CHECK_EQUAL(presets[1].name, std::string("Ours too"));
    }
    CHECK(retricky::settings::cameraPresetPath(folder, "a.toml") == folder / "a.toml");
    CHECK(retricky::settings::cameraPresetPath(folder, "b.toml") == own / "b.toml");
    std::filesystem::remove_all(folder);
}

} // namespace

int main() {
    RUN_TEST(aPresetIsRead);
    RUN_TEST(thereCanBeManyCameras);
    RUN_TEST(numbersHaveToBeInRange);
    RUN_TEST(namesHaveToBeShort);
    RUN_TEST(aFileWithAMistakeIsRefused);
    RUN_TEST(theFilesThatComeWithReTrickyWork);
    RUN_TEST(onlyPresetsThatWorkAreListed);
    RUN_TEST(thePlayersPresetsComeBeforeReTrickys);
    return simple_test::finish();
}
