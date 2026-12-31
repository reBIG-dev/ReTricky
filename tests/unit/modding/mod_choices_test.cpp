#include "retricky/modding/mod_choices.h"

#include "simple_test.h"

#include <filesystem>
#include <fstream>
#include <set>
#include <string>

using namespace mod_choices;

namespace {

const std::filesystem::path kFile =
    std::filesystem::temp_directory_path() / "retricky_mod_choices_test" / "mods.json";
const Folders kFound = {"a", "b", "c", "d \"quoted\" \\ \xC3\xA9"};

using Used = std::set<std::string>;

// The mods that a start of the game uses.
Used start(Choices& choices, ModCategory category, const Folders& found) {
    if (const std::string next = choices.startNext(category, found); !next.empty()) {
        return {next};
    }
    Used used;
    for (const std::string& folder : found) {
        if (choices.isOn(category, folder, found)) {
            used.insert(folder);
        }
    }
    return used;
}

void everythingIsOnAtFirst() {
    Choices choices(kFile);
    CHECK(start(choices, ModCategory::kMaps, kFound) == Used(kFound.begin(), kFound.end()));
    CHECK(start(choices, ModCategory::kTitles, kFound) == Used{"a"});
    CHECK(start(choices, ModCategory::kTitles, {}).empty());
    CHECK(choices.startNext(ModCategory::kTitles, kFound).empty());
    CHECK(!std::filesystem::exists(kFile));
}

void remembersWhatIsOff() {
    Choices choices(kFile);
    choices.setOn(ModCategory::kMaps, "b", false, kFound);
    choices.setOn(ModCategory::kMaps, kFound[3], false, kFound);
    CHECK(choices.write());

    Choices again(kFile);
    CHECK((start(again, ModCategory::kMaps, kFound) == Used{"a", "c"}));
    CHECK(again.isOn(ModCategory::kSkins, "b", kFound));
    again.setOn(ModCategory::kMaps, "b", true, kFound);
    CHECK((start(again, ModCategory::kMaps, kFound) == Used{"a", "b", "c"}));
}

void onlyOneTitleScreenIsOn() {
    Choices choices(kFile);
    choices.setOn(ModCategory::kTitles, "c", true, kFound);
    CHECK(start(choices, ModCategory::kTitles, kFound) == Used{"c"});
    choices.setOn(ModCategory::kTitles, "c", false, kFound);
    CHECK(choices.write());

    Choices again(kFile);
    CHECK(start(again, ModCategory::kTitles, kFound).empty());
    again.setOn(ModCategory::kTitles, "c", true, kFound);
    CHECK((start(again, ModCategory::kTitles, {"a", "b"}) == Used{"a"})); // It was taken out.
}

void anyNumberOfTheOthersIsOn() {
    for (const ModCategory category : {ModCategory::kCameras, ModCategory::kUi}) {
        Choices choices(kFile);
        CHECK_EQUAL(start(choices, category, kFound).size(), kFound.size());
        for (const std::string& folder : kFound) {
            choices.setOn(category, folder, false, kFound);
        }
        CHECK(start(choices, category, kFound).empty());
        choices.setOn(category, "a", true, kFound);
        choices.setOn(category, "c", true, kFound);
        CHECK(choices.write());
        CHECK((start(choices, category, {"a", "b", "c", "new"}) == Used{"a", "c", "new"}));

        Choices again(kFile);
        again.rename(category, "b", "b2");
        again.rename(category, "a", "a2");
        CHECK((start(again, category, {"a2", "b2", "c"}) == Used{"a2", "c"}));
    }

    // Test versions of 1.1 kept only the one that was on.
    std::ofstream(kFile) << R"({"ui": {"on": "a"}})";
    Choices older(kFile);
    CHECK_EQUAL(start(older, ModCategory::kUi, kFound).size(), kFound.size());
}

void takesTurnsInOrder() {
    Choices choices(kFile);
    choices.setRotation(ModCategory::kTitles, {"c", "a", "b"}, false);
    CHECK(choices.write());
    for (const char* expected : {"c", "a", "b", "c"}) {
        Choices nextStart(kFile);
        CHECK(start(nextStart, ModCategory::kTitles, kFound) == Used{expected});
    }

    // One of them is taken out of the folder.
    Choices fewer(kFile);
    CHECK((start(fewer, ModCategory::kTitles, {"b", "c"}) == Used{"b"}));
}

void takesTurnsAtRandom() {
    Choices choices(kFile);
    choices.setRotation(ModCategory::kTitles, {"a", "b", "c"}, true);
    Used seen;
    std::string last;
    for (int i = 0; i < 200; ++i) {
        const Used used = start(choices, ModCategory::kTitles, kFound);
        CHECK(used.size() == 1 && *used.begin() != last);
        last = *used.begin();
        seen.insert(last);
    }
    CHECK_EQUAL(seen.size(), std::size_t{3});
}

void switchingOffLeavesTheRotation() {
    Choices choices(kFile);
    choices.setRotation(ModCategory::kTitles, {"a", "b", "c"}, false);
    CHECK(choices.isOn(ModCategory::kTitles, "b", kFound));
    CHECK(!choices.isOn(ModCategory::kTitles, kFound[3], kFound));

    choices.setOn(ModCategory::kTitles, "a", false, kFound);
    CHECK((choices.rotation(ModCategory::kTitles, kFound).mods == Folders{"b", "c"}));
    choices.setOn(ModCategory::kTitles, "b", false, kFound);
    CHECK(choices.rotation(ModCategory::kTitles, kFound).mods.empty());
    CHECK(start(choices, ModCategory::kTitles, kFound) == Used{"c"});

    // Choosing one that takes no turns ends it too: only one can be on.
    choices.setRotation(ModCategory::kTitles, {"a", "b"}, false);
    choices.setOn(ModCategory::kTitles, "c", true, kFound);
    CHECK(start(choices, ModCategory::kTitles, kFound) == Used{"c"});
}

void endingItKeepsTheLastOne() {
    Choices choices(kFile);
    choices.setRotation(ModCategory::kTitles, {"a", "b"}, false);
    start(choices, ModCategory::kTitles, kFound);
    start(choices, ModCategory::kTitles, kFound);
    choices.endRotation(ModCategory::kTitles);
    CHECK(start(choices, ModCategory::kTitles, kFound) == Used{"b"});
}

void onlyTitleScreensTakeTurns() {
    Choices choices(kFile);
    choices.setRotation(ModCategory::kSkins, {"a", "b"}, false);
    CHECK(choices.rotation(ModCategory::kSkins, kFound).mods.empty());

    // From a file that says otherwise, too.
    std::filesystem::create_directories(kFile.parent_path());
    std::ofstream(kFile) << R"({"maps": {"rotation": ["a", "b"], "off": ["c"]}})";
    choices.read();
    CHECK((start(choices, ModCategory::kMaps, kFound) == Used{"a", "b", kFound[3]}));
}

void settingItAgainKeepsWhoseTurnItWas() {
    Choices choices(kFile);
    choices.setRotation(ModCategory::kTitles, {"a", "b", "c"}, false);
    choices.setOn(ModCategory::kMaps, "b", false, kFound);
    CHECK_EQUAL(choices.startNext(ModCategory::kTitles, kFound), std::string("a"));
    choices.setRotation(ModCategory::kTitles, {"c", "a", "b"}, false);
    CHECK_EQUAL(choices.startNext(ModCategory::kTitles, kFound), std::string("b"));

    Choices again(kFile);
    CHECK_EQUAL(again.rotation(ModCategory::kTitles, kFound).last, std::string("b"));
    CHECK(!again.isOn(ModCategory::kMaps, "b", kFound));
    CHECK(again.rotation(ModCategory::kTitles, {"a"}).mods.empty()); // One has nobody to wait for.
}

void aDamagedFileCountsAsNone() {
    std::filesystem::create_directories(kFile.parent_path());
    std::ofstream(kFile) << "{ \"maps\": ";
    Choices choices(kFile);
    CHECK_EQUAL(start(choices, ModCategory::kMaps, kFound).size(), kFound.size());
}

void run(void (*test)()) {
    std::filesystem::remove_all(kFile.parent_path());
    test();
    std::filesystem::remove_all(kFile.parent_path());
}

} // namespace

int main() {
    RUN_TEST([] { run(everythingIsOnAtFirst); });
    RUN_TEST([] { run(remembersWhatIsOff); });
    RUN_TEST([] { run(onlyOneTitleScreenIsOn); });
    RUN_TEST([] { run(anyNumberOfTheOthersIsOn); });
    RUN_TEST([] { run(takesTurnsInOrder); });
    RUN_TEST([] { run(takesTurnsAtRandom); });
    RUN_TEST([] { run(switchingOffLeavesTheRotation); });
    RUN_TEST([] { run(endingItKeepsTheLastOne); });
    RUN_TEST([] { run(onlyTitleScreensTakeTurns); });
    RUN_TEST([] { run(settingItAgainKeepsWhoseTurnItWas); });
    RUN_TEST([] { run(aDamagedFileCountsAsNone); });
    return simple_test::finish();
}
