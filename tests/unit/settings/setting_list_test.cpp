#include "retricky/settings/setting_list.h"

#include "simple_test.h"

#include <algorithm>
#include <set>
#include <string>
#include <vector>

using retricky::settings::Choice;
using retricky::settings::GameSettings;
using retricky::settings::kTabs;
using retricky::settings::Setting;
using retricky::settings::Tab;

// A setting whose default is not one of its choices would show a wrong value.
void everyDefaultIsAChoice() {
    const GameSettings defaults;
    for (const Setting& setting : retricky::settings::describeSettings()) {
        const std::string value = setting.read(defaults);
        CHECK(std::any_of(setting.choices.begin(), setting.choices.end(),
                          [&](const Choice& choice) { return choice.value == value; }));
    }
}

// Each choice must be kept by the settings, and by the file they are saved in.
void everyChoiceReadsBackTheSame() {
    for (const Setting& setting : retricky::settings::describeSettings()) {
        if (setting.name == "Discord Rich Presence") {
            continue; // Not ready yet: always shows Off.
        }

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
    for (const Setting& setting : retricky::settings::describeSettings()) {
        CHECK(std::any_of(kTabs.begin(), kTabs.end(),
                          [&](const Tab& tab) { return setting.tab == tab.name; }));
        CHECK(!setting.note.empty());
        // A button that opens a folder has one choice, the button's text.
        CHECK(setting.folder ? setting.choices.size() == 1 : setting.choices.size() >= 2);
        CHECK(names.insert(setting.name).second);
    }
}

void shadowSoftnessNeedsSoftShadows() {
    for (const Setting& setting : retricky::settings::describeSettings()) {
        if (setting.name == "Discord Rich Presence") {
            continue; // Not ready yet: see discordCannotBeChangedYet.
        }
        GameSettings settings;
        settings.unlockEverything = true;
        settings.fullStats = true;
        settings.softShadows = false;
        if (setting.name == "Shadow softness") {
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

void statsCheatsNeedUnlockEverything() {
    const std::vector<Setting> list = retricky::settings::describeSettings();
    const Setting full = settingNamed(list, "Unlock full stats");
    const Setting broken = settingNamed(list, "Unlock broken stats");
    CHECK(broken.slider);
    CHECK_EQUAL(broken.choices.front().label, std::string("Off"));
    CHECK_EQUAL(broken.choices.back().label, std::string("200"));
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

void alwaysTrickyWorksByItself() {
    const Setting tricky = settingNamed(retricky::settings::describeSettings(), "Always TRICKY");
    GameSettings settings;
    CHECK(tricky.canBeChanged(settings));
    tricky.write(settings, "on");
    CHECK(settings.alwaysTricky);
    CHECK(!settings.unlockEverything);
}

void discordCannotBeChangedYet() {
    const Setting discord =
        settingNamed(retricky::settings::describeSettings(), "Discord Rich Presence");
    CHECK_EQUAL(discord.tab, std::string("misc"));
    CHECK(!discord.canBeChanged(GameSettings{}));
    CHECK_EQUAL(discord.read(GameSettings{}), std::string("off"));
}

void cameraViewIsLeftOutUntilFirstPersonIsReady() {
    const std::vector<Setting> list = retricky::settings::describeSettings();
    const bool listed = std::any_of(list.begin(), list.end(), [](const Setting& setting) {
        return setting.name == "Camera view";
    });
    CHECK_EQUAL(listed, retricky::settings::kFirstPersonReady);
}

void theCheatsShareOneHeading() {
    std::vector<std::string> cheats;
    std::vector<std::string> headings; // Each with its tab.
    const Setting* previous = nullptr;

    const std::vector<Setting> list = retricky::settings::describeSettings();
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

    CHECK(headings ==
          std::vector<std::string>({"display: HUD", "gameplay: Cheats", "misc: Folders"}));
    CHECK(cheats == std::vector<std::string>({"Unlock everything", "Unlock full stats",
                                              "Unlock broken stats", "Always TRICKY"}));
}

int main() {
    RUN_TEST(everyDefaultIsAChoice);
    RUN_TEST(everyChoiceReadsBackTheSame);
    RUN_TEST(everyRowIsComplete);
    RUN_TEST(shadowSoftnessNeedsSoftShadows);
    RUN_TEST(statsCheatsNeedUnlockEverything);
    RUN_TEST(alwaysTrickyWorksByItself);
    RUN_TEST(discordCannotBeChangedYet);
    RUN_TEST(cameraViewIsLeftOutUntilFirstPersonIsReady);
    RUN_TEST(theCheatsShareOneHeading);
    return simple_test::finish();
}
