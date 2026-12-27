#include "setting_previews.h"

#include "retricky/settings/setting_list.h"

#include "simple_test.h"

#include <algorithm>
#include <filesystem>
#include <string>

using namespace retricky;

// PREVIEWS_FOLDER is assets/previews.
void everyChoiceOfItsSettingsHasAPicture() {
    const auto settings = settings::describeSettings({});
    for (const launcher::SettingPreview& listed : launcher::settingPreviews()) {
        const auto setting =
            std::ranges::find(settings, std::string(listed.setting), &settings::Setting::name);
        CHECK(setting != settings.end());
        CHECK(std::filesystem::exists(std::filesystem::path(PREVIEWS_FOLDER) / listed.picture));
        CHECK(!listed.caption.empty());
        for (const settings::Choice& choice : setting->choices) {
            CHECK(launcher::previewFor(setting->name, choice.value) != nullptr);
        }
    }
}

void slidersShowTheClosestPicture() {
    CHECK(launcher::previewFor("Shadow Softness", "50")->picture == "shadows-soft-50.png");
    CHECK(launcher::previewFor("Shadow Softness", "60")->picture == "shadows-soft-50.png");
    CHECK(launcher::previewFor("Shadow Softness", "65")->picture == "shadows-soft-75.png");
    CHECK(launcher::previewFor("Shadow Softness", "95")->picture == "shadows-soft-100.png");
}

void otherChoicesHaveNone() {
    CHECK(launcher::previewFor("Race HUD Shape", "2:1") == nullptr);
    CHECK(launcher::previewFor("Snowfall", "always") == nullptr);
    CHECK(launcher::previewFor("Texture Pack", "") == nullptr);
}

int main() {
    RUN_TEST(everyChoiceOfItsSettingsHasAPicture);
    RUN_TEST(slidersShowTheClosestPicture);
    RUN_TEST(otherChoicesHaveNone);
    return simple_test::finish();
}
