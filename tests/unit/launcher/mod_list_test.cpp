#include "mod_list.h"

#include "simple_test.h"

#include <filesystem>
#include <fstream>
#include <string>

using namespace retricky::launcher;

namespace {

const std::filesystem::path kWork =
    std::filesystem::temp_directory_path() / "retricky-mod-list-test";
const std::filesystem::path kUserData = kWork / "user-data";

void addPackage(const std::string& folder, const std::string& title, const std::string& type) {
    const std::filesystem::path package = kWork / "mods" / folder;
    std::filesystem::create_directories(package);
    std::ofstream(package / "texture.json")
        << R"({"title": ")" << title << R"(", "version": "1.2", "author": "Me", "type": ")" << type
        << R"(", "rider": "mac", "outfit": 1, "files": [{"file": "x.xsh", )"
        << R"("textures": [{"index": 0, "keys": ["1"]}]}]})";
}

void addMenuPackages() {
    addPackage("ui/one", "Alpha", "ui");
    addPackage("ui/two", "beta", "ui");
    addPackage("ui/three", "Gamma", "ui");
}

std::string labelOf(const ModList& list, const std::string& name) {
    for (const ModList::Tab& tab : list.tabs()) {
        if (tab.name == name) {
            return tab.label;
        }
    }
    return "";
}

void showsTheModsOfATab() {
    addMenuPackages();
    addPackage("skins/suit", "Suit", "skin");
    ModList list(kUserData);
    CHECK_EQUAL(labelOf(list, "ui"), std::string("UI (3)"));
    CHECK_EQUAL(labelOf(list, "skins"), std::string("Skins (1)"));
    CHECK_EQUAL(labelOf(list, "packs"), std::string());      // None, so no tab.
    CHECK(list.rows().empty() && !list.emptyText().empty()); // Maps.

    list.chooseTab("ui");
    CHECK_EQUAL(list.rows().size(), std::size_t{3});
    CHECK_EQUAL(list.rows()[0].details, std::string("v1.2 by Me"));
    CHECK_EQUAL(list.rows()[1].title, std::string("beta"));
    CHECK_EQUAL(list.summary(), std::string("1 of 3 UI mods active"));

    list.chooseTab("music");
    CHECK(list.rows().empty() && !list.emptyText().empty());
    list.toggle(0); // Nothing there.
    list.highlight(0);
    CHECK(!list.isHighlighting());
}

void switchesModsOnAndOff() {
    addMenuPackages();
    addPackage("skins/suit", "Suit", "skin");
    ModList list(kUserData);
    list.chooseTab("ui");
    list.toggle(2);
    CHECK(!list.rows()[0].on && !list.rows()[1].on && list.rows()[2].on);
    list.chooseTab("skins");
    list.toggle(0);
    list.toggle(5);
    CHECK(!list.canRotate());
    list.highlight(0);
    CHECK(!list.isHighlighting());

    ModList again(kUserData);
    again.chooseTab("skins");
    CHECK(!again.rows()[0].on);
    again.chooseTab("ui");
    CHECK(again.rows()[2].on);
    again.toggle(2);
    CHECK_EQUAL(again.summary(), std::string("0 of 3 UI mods active"));
}

void setsModsInRotation() {
    addMenuPackages();
    ModList list(kUserData);
    list.chooseTab("ui");
    list.highlight(2);
    CHECK(!list.setRotation());
    list.highlight(0);
    CHECK_EQUAL(list.rows()[2].turn, std::string("1"));
    CHECK_EQUAL(list.rows()[0].turn, std::string("2"));
    CHECK(list.setRotation());
    CHECK(list.isRotating() && !list.isRandom() && !list.isHighlighting());
    CHECK_EQUAL(list.summary(), std::string("2 of 3 UI mods taking turns. Next: Gamma"));

    list.setRandom(true);
    CHECK(list.isRandom());
    CHECK_EQUAL(list.rows()[0].turn, std::string("Random"));
    CHECK_EQUAL(list.rows()[1].turn, std::string());

    // Adding one keeps the others.
    list.highlight(1);
    CHECK_EQUAL(list.rows()[1].turn, std::string("3"));
    CHECK(list.setRotation());
    CHECK(list.isRandom());

    ModList again(kUserData);
    again.chooseTab("ui");
    CHECK(again.isRotating() && again.isRandom());
    again.endRotation();
    CHECK(!again.isRotating());
    CHECK_EQUAL(again.summary(), std::string("1 of 3 UI mods active"));
}

void copesWithModsThatGo() {
    addMenuPackages();
    addPackage("packs/pack", "Pack", "skin");
    ModList list(kUserData);
    CHECK_EQUAL(labelOf(list, "packs"), std::string("Packs (1)"));
    list.chooseTab("packs");
    list.highlight(0);
    std::filesystem::remove_all(kWork / "mods" / "packs");
    CHECK_EQUAL(list.refresh(), std::size_t{3});
    CHECK_EQUAL(list.tab(), std::string("maps"));
    CHECK(!list.isHighlighting());

    list.nextTab(-1);
    CHECK_EQUAL(list.tab(), std::string("ui"));
    list.nextTab(1);
    CHECK_EQUAL(list.tab(), std::string("maps"));
}

void run(void (*test)()) {
    std::filesystem::remove_all(kWork);
    test();
    std::filesystem::remove_all(kWork);
}

} // namespace

int main() {
    RUN_TEST([] { run(showsTheModsOfATab); });
    RUN_TEST([] { run(switchesModsOnAndOff); });
    RUN_TEST([] { run(setsModsInRotation); });
    RUN_TEST([] { run(copesWithModsThatGo); });
    return simple_test::finish();
}
