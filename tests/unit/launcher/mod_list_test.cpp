#include "mod_list.h"

#include "retricky/settings/camera_presets.h"
#include "retricky/settings/players_files.h"
#include "retricky/settings/setting_list.h"

#include "simple_test.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

using namespace retricky::launcher;
using retricky::settings::GameSettings;
namespace settings = retricky::settings;

namespace {

const std::filesystem::path kWork =
    std::filesystem::temp_directory_path() / "retricky-mod-list-test";
const std::filesystem::path kUserData = kWork / "user-data";
const std::string kPng = "\x89PNG\r\n\x1A\n and the rest";
const std::string kMap =
    std::string("\xC0\xFB\0\x20\0\x01\0\0\x80\0\0\x10", 12) + "data/models/custom.rmc";

void addFile(const std::string& name, const std::string& contents) {
    const std::filesystem::path file = kWork / "mods" / name;
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << contents;
}

void addPackage(const std::string& folder, const std::string& title) {
    addFile(folder + "/texture.json",
            R"({"title": ")" + title + R"(", "version": "1.2", "author": "Me", "files": [{}]})");
}

void addTitles() {
    addFile("ui/title/alpha.png", kPng);
    addFile("ui/title/beta.png", kPng);
    addFile("ui/title/gamma.png", kPng);
}

void addCameras() {
    const std::string camera = "[camera1]\nname = \"Close\"\nstart_from = \"near\"\n";
    addFile("ui/camera/one.toml", "[preset]\nname = \"First\"\nauthor = \"Me\"\n" + camera);
    addFile("ui/camera/two.toml", "[preset]\nname = \"Second\"\n" + camera);
}

ModList listOn(const std::string& tab, const GameSettings& settings = {}) {
    ModList list(kUserData);
    list.refresh(settings);
    list.chooseTab(tab);
    return list;
}

// The settings with what was chosen on the Mods screen.
GameSettings settingsOf(const ModList& list) {
    GameSettings settings;
    settings.titleArtwork = list.inSettings().titleArtwork;
    settings.cameraPreset = list.inSettings().cameraPreset;
    return settings;
}

void withoutModsItSaysWhereToPutThem() {
    ModList list = listOn("maps");
    const std::string order[] = {"maps", "skins", "boards", "music", "ui"};
    for (const std::string& tab : order) {
        CHECK_EQUAL(list.tab(), tab);
        CHECK(list.rows().empty() && !list.emptyText().empty() && !list.note().empty());
        list.toggle(0); // Nothing there.
        list.highlight(0);
        CHECK(!list.isHighlighting() && !list.canRotate());
        list.nextTab(1);
    }
    CHECK_EQUAL(list.tab(), std::string("maps"));
    list.nextTab(-1);
    CHECK_EQUAL(list.tab(), std::string("ui"));
    CHECK_EQUAL(list.tabs()[0].label, std::string("Maps (0)"));
}

void saysWhatComesInVersion2() {
    for (const char* tab : {"maps", "skins", "boards", "ui"}) {
        CHECK(listOn(tab).note().find("v2.0") != std::string::npos);
    }
    CHECK(listOn("music").note().find("later version") != std::string::npos);
}

void switchesModsOnAndOff() {
    addFile("maps/b/custom.big", kMap);
    addFile("maps/a/custom.big", kMap);
    addFile("maps/a/Slopesmith.json", R"({"title": "Zebra Run", "author": "Unknown"})");
    addFile("music/song/one.mp3", "x");
    ModList list = listOn("maps");
    CHECK_EQUAL(list.rows().size(), std::size_t{2});
    CHECK_EQUAL(list.rows()[0].title, std::string("b"));
    CHECK_EQUAL(list.rows()[1].title, std::string("Zebra Run"));
    CHECK_EQUAL(list.rows()[1].details, std::string());
    CHECK_EQUAL(list.summary(), std::string("2 of 2 maps switched on"));
    list.toggle(1);
    list.chooseTab("music");
    list.toggle(0);

    ModList again = listOn("maps");
    CHECK(again.rows()[0].on && !again.rows()[1].on);
    again.chooseTab("music");
    CHECK_EQUAL(again.summary(), std::string("0 of 1 music mod switched on"));
}

void anyNumberOfUiModsIsOn() {
    addPackage("ui/one", "Alpha");
    addPackage("ui/two", "beta");
    ModList list = listOn("ui");
    CHECK_EQUAL(list.rows()[0].details, std::string("v1.2 by Me"));
    CHECK(list.rows()[0].on && list.rows()[1].on);
    list.toggle(0);
    CHECK(!list.rows()[0].on && list.rows()[1].on);
    list.toggle(0);
    CHECK(list.rows()[0].on && list.rows()[1].on);
    CHECK(!list.canRotate());
}

void saysWhatIsWrongWithAMod() {
    addFile("skins/broken/texture.json", "{\"title\": ");
    addFile("skins/empty/texture.json", "{}");
    addFile("skins/list/texture.json", "[1]");
    addFile("skins/none/readme.txt", "x");
    addFile("skins/.hidden/texture.json", "{}");
    addFile("maps/other/custom.big", "something else");
    addFile("ui/camera/bad.toml", "[preset]\nname = 5");
    addFile("ui/title/bad.png", "not a picture");
    addFile("ui/camera-mod/x.toml", "x");
    ModList list = listOn("skins");
    CHECK_EQUAL(list.rows().size(), std::size_t{4});
    for (int i = 0; i < 4; ++i) {
        CHECK(list.rows()[static_cast<std::size_t>(i)].broken);
        list.toggle(i);
        CHECK(!list.rows()[static_cast<std::size_t>(i)].on);
    }
    CHECK_EQUAL(list.rows()[0].details, std::string("Its texture.json is damaged."));

    for (const char* tab : {"maps", "ui"}) {
        list.chooseTab(tab);
        CHECK(!list.rows().empty());
        for (const ModList::Row& row : list.rows()) {
            CHECK(row.broken && !row.on && !row.details.empty());
        }
    }
}

void staysInTheModsFolder() {
    addPackage("skins/suit", "Suit");
    addFile("outside.png", kPng);
    addFile("skins/suit/texture.json",
            R"({"title": "Suit", "preview": "../../outside.png", "files": [{}]})");
    ModList list = listOn("skins");
    CHECK_EQUAL(list.rows()[0].picture, std::string());
    addFile("skins/suit/preview.png", kPng);
    list.refresh({});
    CHECK_EQUAL(list.rows()[0].picture, std::string("skins/suit/preview.png"));

    std::filesystem::create_directories(kWork / "elsewhere");
    std::error_code notAllowed; // Without rights to make links, there is nothing to check.
    std::filesystem::create_directory_symlink(kWork / "elsewhere", kWork / "mods/skins/link",
                                              notAllowed);
    if (!notAllowed) {
        list.refresh({});
        CHECK(list.rows()[0].broken);
    }
}

void copesWithOddNames() {
    addPackage("skins/caf\\u00e9", "A \\\"quoted\\\" <b> {{x}} \\ud800 title");
    // Half of a character, which Windows allows in a name, and on Linux any bytes.
#ifdef _WIN32
    const std::wstring odd(1, wchar_t{0xD800});
#else
    const std::string odd = "\xFF";
#endif
    std::error_code ignored; // Not possible on every system.
    std::filesystem::create_directories(kWork / "mods/skins" / odd, ignored);
    std::filesystem::path picture = kWork / "mods/ui/title" / odd;
    picture += ".png";
    std::filesystem::create_directories(picture.parent_path());
    std::ofstream(picture, std::ios::binary) << kPng;
    CHECK_EQUAL(listOn("skins").rows().size(), std::size_t{1});
    CHECK(listOn("ui").rows().empty());
}

// What can be chosen under Camera Presets, in the launcher and with F1.
std::vector<std::string> camerasToChooseFrom() {
    std::vector<std::string> labels;
    const auto list = settings::describeSettings(settings::findPlayersFiles(kUserData));
    const auto cameras =
        std::ranges::find(list, std::string("Camera Presets"), &settings::Setting::name);
    for (const settings::Choice& choice : cameras->choices) {
        labels.push_back(choice.label);
    }
    return labels;
}

using Labels = std::vector<std::string>;

void anyNumberOfCameraPresetsIsOn() {
    addCameras();
    addFile("ui/camera/cams/three.toml",
            "[preset]\nname = \"Third\"\n[camera1]\nname = \"Close\"\n");
    ModList list = listOn("ui");
    CHECK_EQUAL(list.rows().size(), std::size_t{3});
    CHECK_EQUAL(list.rows()[0].heading, std::string("Camera presets"));
    CHECK_EQUAL(list.rows()[0].details, std::string("by Me"));
    CHECK(list.rows()[0].on && list.rows()[1].on && list.rows()[2].on);
    CHECK_EQUAL(list.summary(),
                std::string("Title screen: ReTricky. Cameras: SSX Tricky, 3 to choose from"));
    CHECK(camerasToChooseFrom() == Labels({"SSX Tricky", "First", "Second", "Third"}));

    // Switching one changes no other, nor which one is in use.
    list.toggle(1);
    CHECK(list.rows()[0].on && !list.rows()[1].on && list.rows()[2].on);
    CHECK_EQUAL(list.inSettings().cameraPreset, std::string());
    CHECK(camerasToChooseFrom() == Labels({"SSX Tricky", "First", "Third"}));

    // It is kept, and one that is new is on.
    addFile("ui/camera/four.toml", "[preset]\nname = \"Fourth\"\n[camera1]\nname = \"Close\"\n");
    ModList again = listOn("ui");
    CHECK_EQUAL(again.rows()[0].title, std::string("Fourth"));
    CHECK(again.rows()[0].on && again.rows()[1].on && !again.rows()[2].on && again.rows()[3].on);

    for (const int row : {0, 1, 3}) {
        again.toggle(row);
    }
    CHECK_EQUAL(again.summary(), std::string("Title screen: ReTricky. Cameras: SSX Tricky"));
    CHECK(camerasToChooseFrom() == Labels{"SSX Tricky"});
    for (const int row : {0, 1, 2, 3}) {
        again.toggle(row);
    }
    CHECK_EQUAL(camerasToChooseFrom().size(), std::size_t{5});
}

void theCameraPresetInUseIsASetting() {
    addCameras();
    GameSettings settings;
    settings.cameraPreset = "two.toml"; // As from a version where only one could be on.
    ModList list = listOn("ui", settings);
    CHECK(list.rows()[0].on && list.rows()[1].on);
    CHECK_EQUAL(list.rows()[0].turn, std::string());
    CHECK_EQUAL(list.rows()[1].turn, std::string("In use"));
    CHECK_EQUAL(list.summary(),
                std::string("Title screen: ReTricky. Cameras: Second, 2 to choose from"));

    list.toggle(0);
    list.toggle(0);
    CHECK_EQUAL(list.inSettings().cameraPreset, std::string("two.toml"));
    CHECK(settings::isCameraPresetOn(kUserData, "two.toml"));

    // Without it, the game's own cameras. Back on, it can be chosen again.
    list.toggle(1);
    CHECK_EQUAL(list.inSettings().cameraPreset, std::string());
    CHECK_EQUAL(list.rows()[1].turn, std::string());
    CHECK(!settings::isCameraPresetOn(kUserData, "two.toml"));
    list.toggle(1);
    CHECK_EQUAL(list.inSettings().cameraPreset, std::string());
    CHECK(list.rows()[1].on);
}

void onlyOneTitleScreenIsOn() {
    addTitles();
    ModList list = listOn("ui");
    CHECK_EQUAL(list.rows()[1].title, std::string("beta"));
    CHECK(list.rows()[0].on); // Shown until the player chooses.
    list.toggle(2);
    CHECK(!list.rows()[0].on && !list.rows()[1].on && list.rows()[2].on);
    CHECK_EQUAL(list.inSettings().titleArtwork, std::string("gamma.png"));
    list.toggle(2);
    CHECK_EQUAL(list.inSettings().titleArtwork, std::string("retricky"));
}

void setsTitleScreensInRotation() {
    addTitles();
    addCameras();
    ModList list = listOn("ui");
    list.highlight(3); // A camera preset takes no turns.
    CHECK(!list.isHighlighting());
    list.highlight(2);
    CHECK(!list.setRotation());
    list.highlight(0);
    CHECK_EQUAL(list.rows()[2].turn, std::string("1"));
    CHECK_EQUAL(list.rows()[0].turn, std::string("2"));
    CHECK(list.setRotation());
    CHECK(list.isRotating() && !list.isRandom() && !list.isHighlighting());
    CHECK_EQUAL(list.summary(),
                std::string("2 title screens take turns. Next: gamma. Cameras: SSX Tricky, 2 to "
                            "choose from"));
    CHECK_EQUAL(list.inSettings().titleArtwork, std::string("rotation"));

    list.setRandom(true);
    CHECK_EQUAL(list.rows()[0].turn, std::string("Random"));
    CHECK(list.rows()[0].on && !list.rows()[1].on && list.rows()[2].on);

    // Adding one keeps the others.
    list.highlight(1);
    CHECK_EQUAL(list.rows()[1].turn, std::string("3"));
    CHECK(list.setRotation());

    ModList again = listOn("ui", settingsOf(list));
    CHECK(again.isRotating() && again.isRandom());
    again.toggle(2);
    CHECK(again.isRotating());
    again.toggle(1); // Leaves one.
    CHECK(!again.isRotating());
    CHECK_EQUAL(again.inSettings().titleArtwork, std::string("alpha.png"));
}

void theOneWhoseTurnItWasStaysOn() {
    addTitles();
    ModList list = listOn("ui");
    list.highlight(0);
    list.highlight(1);
    list.setRotation();
    for (int start = 0; start < 2; ++start) {
        mod_choices::Choices ofTheGame(mod_choices::choicesFile(kUserData));
        ofTheGame.startNext(ModCategory::kTitles, {"alpha.png", "beta.png"});
    }
    list.refresh(settingsOf(list));
    CHECK(list.summary().find("Next: alpha") != std::string::npos);
    list.endRotation();
    CHECK(!list.isRotating() && list.rows()[1].on);
}

void switchingOnAnotherEndsTheRotation() {
    addTitles();
    ModList list = listOn("ui");
    list.highlight(0);
    list.highlight(1);
    list.setRotation();
    list.toggle(2);
    CHECK(!list.isRotating() && list.rows()[2].on && !list.rows()[0].on);
}

void copesWithModsThatGo() {
    addTitles();
    ModList list = listOn("ui");
    list.highlight(0);
    list.highlight(1);
    list.setRotation();
    std::filesystem::remove(kWork / "mods/ui/title/alpha.png");
    CHECK_EQUAL(list.refresh(settingsOf(list)), std::size_t{2});
    CHECK(!list.isRotating());
    CHECK(list.rows()[0].on);
}

void run(void (*test)()) {
    std::filesystem::remove_all(kWork);
    test();
    std::filesystem::remove_all(kWork);
}

} // namespace

int main() {
    RUN_TEST([] { run(withoutModsItSaysWhereToPutThem); });
    RUN_TEST([] { run(saysWhatComesInVersion2); });
    RUN_TEST([] { run(switchesModsOnAndOff); });
    RUN_TEST([] { run(anyNumberOfUiModsIsOn); });
    RUN_TEST([] { run(saysWhatIsWrongWithAMod); });
    RUN_TEST([] { run(staysInTheModsFolder); });
    RUN_TEST([] { run(copesWithOddNames); });
    RUN_TEST([] { run(anyNumberOfCameraPresetsIsOn); });
    RUN_TEST([] { run(theCameraPresetInUseIsASetting); });
    RUN_TEST([] { run(onlyOneTitleScreenIsOn); });
    RUN_TEST([] { run(setsTitleScreensInRotation); });
    RUN_TEST([] { run(theOneWhoseTurnItWasStaysOn); });
    RUN_TEST([] { run(switchingOnAnotherEndsTheRotation); });
    RUN_TEST([] { run(copesWithModsThatGo); });
    return simple_test::finish();
}
