#include "setting_previews.h"

#include "retricky/settings/setting_list.h"

#include "simple_test.h"

#include <algorithm>
#include <filesystem>
#include <string>

using namespace retricky;

// PREVIEWS_FOLDER is assets/previews.
void everyRaceHudShapeHasAPicture() {
    const auto settings = settings::describeSettings({});
    const auto shape =
        std::ranges::find(settings, std::string("Race HUD Shape"), &settings::Setting::name);
    CHECK(shape != settings.end());
    for (const settings::Choice& choice : shape->choices) {
        const launcher::SettingPreview* preview = launcher::previewFor(shape->name, choice.value);
        CHECK(preview != nullptr);
        CHECK(std::filesystem::exists(std::filesystem::path(PREVIEWS_FOLDER) / preview->picture));
        CHECK(!preview->caption.empty());
    }
}

void otherChoicesHaveNone() {
    CHECK(launcher::previewFor("Race HUD Shape", "2:1") == nullptr);
    CHECK(launcher::previewFor("Vertical Sync", "on") == nullptr);
}

int main() {
    RUN_TEST(everyRaceHudShapeHasAPicture);
    RUN_TEST(otherChoicesHaveNone);
    return simple_test::finish();
}
