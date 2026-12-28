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

void everythingIsOnAtFirst() {
    Choices choices(kFile);
    CHECK(choices.startWith(ModCategory::kMaps, kFound) == Used(kFound.begin(), kFound.end()));
    CHECK(choices.startWith(ModCategory::kUi, kFound) == Used{"a"});
    CHECK(choices.startWith(ModCategory::kUi, {}).empty());
    CHECK(!std::filesystem::exists(kFile));
}

void remembersWhatIsOff() {
    Choices choices(kFile);
    choices.setOn(ModCategory::kMaps, "b", false, kFound);
    choices.setOn(ModCategory::kMaps, kFound[3], false, kFound);
    CHECK(choices.write());

    Choices again(kFile);
    CHECK((again.startWith(ModCategory::kMaps, kFound) == Used{"a", "c"}));
    CHECK(again.isOn(ModCategory::kSkins, "b", kFound));
    again.setOn(ModCategory::kMaps, "b", true, kFound);
    CHECK((again.startWith(ModCategory::kMaps, kFound) == Used{"a", "b", "c"}));
}

void onlyOneForTheMenusIsOn() {
    Choices choices(kFile);
    choices.setOn(ModCategory::kUi, "c", true, kFound);
    CHECK(choices.startWith(ModCategory::kUi, kFound) == Used{"c"});
    choices.setOn(ModCategory::kUi, "c", false, kFound);
    CHECK(choices.write());

    Choices again(kFile);
    CHECK(again.startWith(ModCategory::kUi, kFound).empty());
    again.setOn(ModCategory::kUi, "c", true, kFound);
    CHECK((again.startWith(ModCategory::kUi, {"a", "b"}) == Used{"a"})); // It was taken out.
}

void takesTurnsInOrder() {
    Choices choices(kFile);
    choices.setRotation(ModCategory::kUi, {"c", "a", "b"}, false);
    CHECK(choices.write());
    for (const char* expected : {"c", "a", "b", "c"}) {
        Choices nextStart(kFile);
        CHECK(nextStart.startWith(ModCategory::kUi, kFound) == Used{expected});
    }

    // One of them is taken out of the folder.
    Choices fewer(kFile);
    CHECK((fewer.startWith(ModCategory::kUi, {"b", "c"}) == Used{"b"}));
}

void takesTurnsAtRandom() {
    Choices choices(kFile);
    choices.setRotation(ModCategory::kUi, {"a", "b", "c"}, true);
    Used seen;
    std::string last;
    for (int i = 0; i < 200; ++i) {
        const Used used = choices.startWith(ModCategory::kUi, kFound);
        CHECK(used.size() == 1 && *used.begin() != last);
        last = *used.begin();
        seen.insert(last);
    }
    CHECK_EQUAL(seen.size(), std::size_t{3});
}

void switchingOffLeavesTheRotation() {
    Choices choices(kFile);
    choices.setRotation(ModCategory::kUi, {"a", "b", "c"}, false);
    CHECK(choices.isOn(ModCategory::kUi, "b", kFound));
    CHECK(!choices.isOn(ModCategory::kUi, kFound[3], kFound));

    choices.setOn(ModCategory::kUi, "a", false, kFound);
    CHECK((choices.rotation(ModCategory::kUi, kFound).mods == Folders{"b", "c"}));
    choices.setOn(ModCategory::kUi, "b", false, kFound);
    CHECK(choices.rotation(ModCategory::kUi, kFound).mods.empty());
    CHECK(choices.startWith(ModCategory::kUi, kFound) == Used{"c"});

    // Choosing one that takes no turns ends it too: only one can be on.
    choices.setRotation(ModCategory::kUi, {"a", "b"}, false);
    choices.setOn(ModCategory::kUi, "c", true, kFound);
    CHECK(choices.startWith(ModCategory::kUi, kFound) == Used{"c"});
}

void endingItKeepsTheLastOne() {
    Choices choices(kFile);
    choices.setRotation(ModCategory::kUi, {"a", "b"}, false);
    choices.startWith(ModCategory::kUi, kFound);
    choices.startWith(ModCategory::kUi, kFound);
    choices.endRotation(ModCategory::kUi);
    CHECK(choices.startWith(ModCategory::kUi, kFound) == Used{"b"});
}

void onlyModsForTheMenusTakeTurns() {
    Choices choices(kFile);
    choices.setRotation(ModCategory::kSkins, {"a", "b"}, false);
    CHECK(choices.rotation(ModCategory::kSkins, kFound).mods.empty());

    // From a file that says otherwise, too.
    std::filesystem::create_directories(kFile.parent_path());
    std::ofstream(kFile) << R"({"maps": {"rotation": ["a", "b"], "off": ["c"]}})";
    choices.read();
    CHECK((choices.startWith(ModCategory::kMaps, kFound) == Used{"a", "b", kFound[3]}));
}

void aDamagedFileCountsAsNone() {
    std::filesystem::create_directories(kFile.parent_path());
    std::ofstream(kFile) << "{ \"maps\": ";
    Choices choices(kFile);
    CHECK_EQUAL(choices.startWith(ModCategory::kMaps, kFound).size(), kFound.size());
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
    RUN_TEST([] { run(onlyOneForTheMenusIsOn); });
    RUN_TEST([] { run(takesTurnsInOrder); });
    RUN_TEST([] { run(takesTurnsAtRandom); });
    RUN_TEST([] { run(switchingOffLeavesTheRotation); });
    RUN_TEST([] { run(endingItKeepsTheLastOne); });
    RUN_TEST([] { run(onlyModsForTheMenusTakeTurns); });
    RUN_TEST([] { run(aDamagedFileCountsAsNone); });
    return simple_test::finish();
}
