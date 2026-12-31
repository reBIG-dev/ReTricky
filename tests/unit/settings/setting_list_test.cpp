#include "retricky/settings/discord_application.h"
#include "retricky/settings/setting_list.h"

#include "simple_test.h"

#include <algorithm>
#include <set>
#include <string>
#include <vector>

using retricky::settings::Choice;
using retricky::settings::GameSettings;
using retricky::settings::kTabs;
using retricky::settings::PlayersFiles;
using retricky::settings::Setting;
using retricky::settings::Tab;

// Something to choose from for every setting that needs it.
const PlayersFiles kFiles{
    {"Bl4ckH4nd", "Another pack"}, {"titlescreen.png", "two.png"}, {{"mine.toml", "My cameras"}}};

// A setting whose default is not one of its choices would show a wrong value.
void everyDefaultIsAChoice() {
    const GameSettings defaults;
    for (const Setting& setting : retricky::settings::describeSettings(kFiles)) {
        const std::string value = setting.read(defaults);
        CHECK(std::any_of(setting.choices.begin(), setting.choices.end(),
                          [&](const Choice& choice) { return choice.value == value; }));
    }
}

// Each choice must be kept by the settings, and by the file they are saved in.
void everyChoiceReadsBackTheSame() {
    for (const Setting& setting : retricky::settings::describeSettings(kFiles)) {
        for (const Choice& choice : setting.choices) {
            GameSettings settings;
            settings.unlockEverything = true; // Full stats and broken stats
            settings.fullStats = true;        // show Off without these.
            setting.write(settings, choice.value);
            CHECK_EQUAL(setting.read(settings), choice.value);
            const auto result = retricky::settings::gameSettingsFromText(settings.fileText());
            CHECK(result.messages.empty());
            CHECK_EQUAL(setting.read(result.settings), choice.value);
        }
    }
}

void everyRowIsComplete() {
    std::set<std::string> names;
    for (const Setting& setting : retricky::settings::describeSettings(kFiles)) {
        CHECK(std::any_of(kTabs.begin(), kTabs.end(),
                          [&](const Tab& tab) { return setting.tab == tab.name; }));
        CHECK(!setting.note.empty());
        // A button that opens a folder has one choice, the button's text.
        CHECK(setting.folder ? setting.choices.size() == 1 : setting.choices.size() >= 2);
        CHECK(names.insert(setting.name).second);
    }
}

void shadowSoftnessNeedsSoftShadows() {
    for (const Setting& setting : retricky::settings::describeSettings(kFiles)) {
        if (setting.name == "Discord Rich Presence") {
            continue; // See discordNeedsAnApplication.
        }

        GameSettings settings;
        settings.unlockEverything = true;
        settings.fullStats = true;
        settings.softShadows = false;
        if (setting.name == "Shadow Softness") {
            CHECK(!setting.canBeChanged(settings));
        }

        settings.softShadows = true;
        CHECK(setting.canBeChanged(settings));
    }
}

Setting settingNamed(const std::vector<Setting>& list, const std::string& name) {
    const auto found = std::find_if(list.begin(), list.end(),
                                    [&](const Setting& setting) { return setting.name == name; });
    CHECK(found != list.end());
    return *found;
}

void theHudsRowsNeedTheHud() {
    const std::vector<Setting> list = retricky::settings::describeSettings(kFiles);
    GameSettings settings;
    settings.raceHud = false;
    CHECK(settingNamed(list, "Race HUD").canBeChanged(settings));
    for (const char* name : {"Race HUD Shape", "Race HUD Size", "Countdown", "Score", "Timer"}) {
        CHECK(!settingNamed(list, name).canBeChanged(settings));
        CHECK(settingNamed(list, name).canBeChanged(GameSettings{}));
    }
}

void theScreenShapesGetWider() {
    const std::vector<Setting> list = retricky::settings::describeSettings(kFiles);
    const std::vector<std::string> shapes = {"4:3", "16:10", "16:9", "21:9", "32:9"};
    for (const char* name : {"Screen Shape", "Race HUD Shape"}) {
        const Setting setting = settingNamed(list, name);
        for (std::size_t i = 0; i < shapes.size(); ++i) {
            CHECK_EQUAL(setting.choices[i].value, shapes[i]);
        }
    }
}

void statsCheatsNeedUnlockEverything() {
    const std::vector<Setting> list = retricky::settings::describeSettings(kFiles);
    const Setting full = settingNamed(list, "Unlock full stats");
    const Setting broken = settingNamed(list, "Unlock broken stats");
    CHECK(broken.slider);
    CHECK_EQUAL(broken.choices.front().label, std::string("Off"));
    CHECK_EQUAL(broken.choices.back().label, std::string("500"));
    GameSettings settings;
    settings.fullStats = true;
    settings.brokenStats = 150;
    CHECK(!full.canBeChanged(settings));
    CHECK(!broken.canBeChanged(settings));
    CHECK_EQUAL(full.read(settings), std::string("off"));
    CHECK_EQUAL(broken.read(settings), std::string("0"));

    settings.unlockEverything = true;
    CHECK(full.canBeChanged(settings));
    CHECK(broken.canBeChanged(settings));
    CHECK_EQUAL(broken.read(settings), std::string("150"));

    settings.fullStats = false;
    CHECK(full.canBeChanged(settings));
    CHECK(!broken.canBeChanged(settings));
    CHECK_EQUAL(broken.read(settings), std::string("0"));
}

void alwaysTrickyAndAlwaysBoostWorkByThemselves() {
    const std::vector<Setting> list = retricky::settings::describeSettings(kFiles);
    GameSettings settings;

    const Setting tricky = settingNamed(list, "Always TRICKY");
    CHECK(tricky.canBeChanged(settings));
    tricky.write(settings, "on");
    CHECK(settings.alwaysTricky);
    CHECK(!settings.alwaysBoost);

    const Setting boost = settingNamed(list, "Always Boost");
    CHECK(boost.canBeChanged(settings));
    boost.write(settings, "on");
    CHECK(settings.alwaysBoost);
    CHECK(!settings.unlockEverything);

    CHECK(!tricky.experimental);
    CHECK(!boost.experimental);
}

void discordNeedsAnApplication() {
    const Setting discord =
        settingNamed(retricky::settings::describeSettings(kFiles), "Discord Rich Presence");
    CHECK_EQUAL(discord.tab, std::string("misc"));
    CHECK_EQUAL(discord.canBeChanged(GameSettings{}),
                !retricky::settings::kDiscordApplicationId.empty());
    CHECK_EQUAL(discord.read(GameSettings{}), std::string("off")); // The player's choice.
}

void cameraViewIsLeftOutUntilFirstPersonIsReady() {
    const std::vector<Setting> list = retricky::settings::describeSettings(kFiles);
    const bool listed = std::any_of(list.begin(), list.end(), [](const Setting& setting) {
        return setting.name == "Camera View";
    });
    CHECK_EQUAL(listed, retricky::settings::kFirstPersonReady);
}

void theCheatsShareOneHeading() {
    std::vector<std::string> cheats;
    std::vector<std::string> headings; // Each with its tab.
    const Setting* previous = nullptr;

    const std::vector<Setting> list = retricky::settings::describeSettings(kFiles);
    for (const Setting& setting : list) {
        if (retricky::settings::startsHeading(setting, previous)) {
            headings.push_back(setting.tab + ": " + setting.heading);
        }

        previous = &setting;
        if (setting.heading == "Cheats") {
            CHECK_EQUAL(setting.tab, std::string("gameplay"));
            cheats.push_back(setting.name);
        }
    }

    CHECK(headings == std::vector<std::string>(
                          {"display: Window Settings", "display: HUD Settings", "display: Other",
                           "graphics: Performance", "graphics: Texture Replacement",
                           "graphics: Visuals/Environment", "graphics: Other", "gameplay: Camera",
                           "gameplay: Cheats", "misc: Preferences", "misc: Folders"}));
    CHECK(cheats ==
          std::vector<std::string>({"Unlock everything", "Unlock full stats", "Unlock broken stats",
                                    "Always TRICKY", "Always Boost"}));
}

void texturePacksAreOfferedByName() {
    const Setting packs =
        settingNamed(retricky::settings::describeSettings(kFiles), "Texture Pack");
    CHECK_EQUAL(packs.choices.size(), std::size_t{3});
    CHECK_EQUAL(packs.choices[0].label, std::string("Off"));
    CHECK_EQUAL(packs.choices[1].label, std::string("Bl4ckH4nd"));
    CHECK(packs.canBeChanged(GameSettings{}));

    GameSettings settings;
    CHECK_EQUAL(packs.read(settings), std::string());
    settings.texturePack = "Taken away";
    CHECK_EQUAL(packs.read(settings), std::string());
}

void cameraPresetsAreOfferedByName() {
    const Setting presets =
        settingNamed(retricky::settings::describeSettings(kFiles), "Camera Presets");
    CHECK_EQUAL(presets.tab, std::string("gameplay"));
    CHECK_EQUAL(presets.choices.size(), std::size_t{2});
    CHECK_EQUAL(presets.choices[0].label, std::string("SSX Tricky"));
    CHECK_EQUAL(presets.choices[1].label, std::string("My cameras"));
    CHECK(presets.canBeChanged(GameSettings{}));

    GameSettings settings;
    presets.write(settings, "mine.toml");
    CHECK_EQUAL(settings.cameraPreset, std::string("mine.toml"));
    settings.cameraPreset = "taken away.toml";
    CHECK_EQUAL(presets.read(settings), std::string());

    CHECK(!settingNamed(retricky::settings::describeSettings({}), "Camera Presets")
               .canBeChanged(settings));
}

void theCameraButtonIsNamedAsOnTheController() {
    using retricky::settings::Control;
    const std::vector<Setting> list = retricky::settings::describeSettings(kFiles);
    const auto swapBack = std::find_if(list.begin(), list.end(), [](const Setting& setting) {
        return setting.name == "Swap menu back button";
    });
    CHECK(swapBack != list.end() && swapBack + 1 != list.end());
    const Setting& button = *(swapBack + 1);
    CHECK_EQUAL(button.name, std::string("Change camera button"));
    CHECK_EQUAL(button.tab, std::string("controls"));
    CHECK_EQUAL(button.choices.size(), retricky::settings::kCameraButtons.size() + 1);
    for (std::size_t i = 1; i < button.choices.size(); ++i) {
        CHECK(retricky::settings::cameraButtonNamed(button.choices[i].value) ==
              retricky::settings::kCameraButtons[i - 1]);
    }

    GameSettings settings;
    const auto shown = [&](std::size_t choice) {
        return retricky::settings::labelOf(button.choices[choice], settings);
    };
    CHECK_EQUAL(shown(0), std::string("None"));
    CHECK(!button.button(settings));
    CHECK_EQUAL(shown(1), std::string("Y"));
    CHECK_EQUAL(shown(2), std::string("B"));
    settings.controllerProfile = "ps2";
    CHECK_EQUAL(shown(0), std::string("None"));
    CHECK_EQUAL(shown(1), std::string("Triangle"));
    CHECK_EQUAL(shown(2), std::string("Circle"));
    CHECK_EQUAL(shown(3), std::string("L Stick Click"));
    CHECK_EQUAL(shown(4), std::string("R Stick Click"));
    settings.controllerProfile = "gamecube";
    CHECK_EQUAL(shown(1), std::string("Y"));
    CHECK_EQUAL(shown(2), std::string("X"));
    settings.controllerProfile = "switch";
    CHECK_EQUAL(shown(1), std::string("X"));
    CHECK_EQUAL(shown(2), std::string("A"));

    button.write(settings, button.choices[1].value);
    CHECK(button.button(settings) == Control::kY);
    button.write(settings, button.choices[4].value);
    CHECK(button.button(settings) == Control::kRightStickClick);
}

void withoutFilesThereIsNothingToChoose() {
    const std::vector<Setting> list = retricky::settings::describeSettings({});
    GameSettings settings;
    settings.texturePack = "Bl4ckH4nd";

    const Setting packs = settingNamed(list, "Texture Pack");
    CHECK(!packs.canBeChanged(settings));
    CHECK_EQUAL(packs.read(settings), std::string());

    // Off or ReTricky, also before there are pictures.
    const Setting menus = settingNamed(list, "Menus");
    CHECK(menus.canBeChanged(settings));
    CHECK_EQUAL(menus.read(settings), std::string("on"));
    menus.write(settings, "off");
    CHECK(!settings.newMenus);
}

void theTitleScreenShowsAPictureUntilThePlayerChooses() {
    const Setting title =
        settingNamed(retricky::settings::describeSettings(kFiles), "Title Screen Artwork");
    GameSettings settings;
    CHECK_EQUAL(title.read(settings), std::string("titlescreen.png"));
    settings.titleArtwork = "two.png";
    CHECK_EQUAL(title.read(settings), std::string("two.png"));
    settings.titleArtwork = "retricky";
    CHECK_EQUAL(title.read(settings), std::string("retricky"));

    const Setting without =
        settingNamed(retricky::settings::describeSettings({}), "Title Screen Artwork");
    CHECK_EQUAL(without.read(GameSettings{}), std::string("retricky"));
}

void titleScreensInRotationAreAChoice() {
    GameSettings settings;
    settings.titleArtwork = "rotation";
    PlayersFiles files = kFiles;
    const Setting without =
        settingNamed(retricky::settings::describeSettings(files), "Title Screen Artwork");
    CHECK_EQUAL(without.read(settings), std::string("titlescreen.png"));

    files.hasTitleRotation = true;
    const Setting title =
        settingNamed(retricky::settings::describeSettings(files), "Title Screen Artwork");
    CHECK_EQUAL(title.read(settings), std::string("rotation"));
    CHECK_EQUAL(title.choices.back().label, std::string("In rotation"));
}

void longNamesAreShortened() {
    PlayersFiles files;
    files.texturePacks = {"A name that is much too long for a row"};
    const Setting packs = settingNamed(retricky::settings::describeSettings(files), "Texture Pack");
    CHECK_EQUAL(packs.choices[1].label, std::string("A name that i..."));
    CHECK_EQUAL(packs.choices[1].value, files.texturePacks[0]);
}

int main() {
    RUN_TEST(everyDefaultIsAChoice);
    RUN_TEST(everyChoiceReadsBackTheSame);
    RUN_TEST(everyRowIsComplete);
    RUN_TEST(shadowSoftnessNeedsSoftShadows);
    RUN_TEST(theHudsRowsNeedTheHud);
    RUN_TEST(theScreenShapesGetWider);
    RUN_TEST(statsCheatsNeedUnlockEverything);
    RUN_TEST(alwaysTrickyAndAlwaysBoostWorkByThemselves);
    RUN_TEST(discordNeedsAnApplication);
    RUN_TEST(cameraViewIsLeftOutUntilFirstPersonIsReady);
    RUN_TEST(theCheatsShareOneHeading);
    RUN_TEST(texturePacksAreOfferedByName);
    RUN_TEST(cameraPresetsAreOfferedByName);
    RUN_TEST(theCameraButtonIsNamedAsOnTheController);
    RUN_TEST(withoutFilesThereIsNothingToChoose);
    RUN_TEST(theTitleScreenShowsAPictureUntilThePlayerChooses);
    RUN_TEST(titleScreensInRotationAreAChoice);
    RUN_TEST(longNamesAreShortened);
    return simple_test::finish();
}
