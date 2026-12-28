// Unpacks zips as people make them, and checks that the settings and the Mods screen find the
// camera presets and title screens in them, where the installer puts them. No download is needed.

#include "mod_installer.h"
#include "mod_list.h"
#include "mod_places.h"

#include "retricky/settings/players_files.h"
#include "retricky/settings/setting_list.h"

#include "simple_test.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

using namespace retricky::launcher;
namespace settings = retricky::settings;

namespace {

const std::filesystem::path kWork =
    std::filesystem::temp_directory_path() / "retricky-mod-installer-test";
const std::filesystem::path kUserData = kWork / "user-data";
const std::filesystem::path kMods = kWork / "mods";
const std::filesystem::path kUi = kMods / "ui";
const std::filesystem::path kPlaces = kUserData / "community-mods.txt";
const std::string kPng = "\x89PNG\r\n\x1A\n and the rest";

using ZipFiles = std::vector<std::pair<std::string, std::string>>; // Names and contents.
using Names = std::vector<std::string>;

std::string preset(const std::string& name) {
    return "[preset]\nname = \"" + name + "\"\nauthor = \"Me\"\n[camera1]\nname = \"Close\"\n";
}

std::uint32_t crcOf(const std::string& contents) {
    std::uint32_t crc = 0xFFFFFFFF;
    for (const char letter : contents) {
        crc ^= static_cast<unsigned char>(letter);
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1) != 0 ? 0xEDB88320 : 0);
        }
    }
    return ~crc;
}

void add(std::string& zip, std::uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) {
        zip.push_back(static_cast<char>(value >> (8 * i)));
    }
}

// A zip without compression.
void writeZip(const std::filesystem::path& path, const ZipFiles& files) {
    std::string zip;
    std::string list;
    for (const auto& [name, contents] : files) {
        const auto place = static_cast<std::uint32_t>(zip.size());
        const auto size = static_cast<std::uint32_t>(contents.size());
        std::string about;
        add(about, 20, 2); // The version that is needed. Then no flags and no compression.
        add(about, 0, 4);
        add(about, 0x5C210000, 4); // 1 January 2026.
        add(about, crcOf(contents), 4);
        add(about, size, 4);
        add(about, size, 4);
        add(about, static_cast<std::uint32_t>(name.size()), 2);
        add(about, 0, 2);

        zip += "PK\x03\x04" + about + name + contents;
        list += "PK\x01\x02";
        add(list, 20, 2);
        list += about;
        add(list, 0, 4); // No comment, the first disk, and nothing about the file.
        add(list, 0, 2);
        add(list, 0, 4);
        add(list, place, 4);
        list += name;
    }
    const auto start = static_cast<std::uint32_t>(zip.size());
    const auto count = static_cast<std::uint32_t>(files.size());
    zip += list + "PK\x05\x06";
    add(zip, 0, 4);
    add(zip, count, 2);
    add(zip, count, 2);
    add(zip, static_cast<std::uint32_t>(list.size()), 4);
    add(zip, start, 4);
    add(zip, 0, 2);
    std::ofstream(path, std::ios::binary) << zip;
}

// As the installer does after a download.
std::string install(const std::string& mod, const ZipFiles& files, const std::string& kind = "ui") {
    const std::filesystem::path work = kUserData / "download";
    std::filesystem::remove_all(work);
    std::filesystem::create_directories(work / "unpacked");
    writeZip(work / "download.zip", files);
    const std::atomic<bool> stopping = false;
    ModPlaces places(kPlaces);
    return unpackMod(work / "download.zip", work / "unpacked", kMods, kind, mod, places, stopping);
}

// All files in the mods folder.
Names filesInMods() {
    Names names;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(kMods)) {
        if (!entry.is_directory()) {
            names.push_back(entry.path().lexically_relative(kMods).generic_string());
        }
    }
    std::ranges::sort(names);
    return names;
}

std::string textIn(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

void addFile(const std::string& name, const std::string& contents) {
    std::filesystem::create_directories((kMods / name).parent_path());
    std::ofstream(kMods / name, std::ios::binary) << contents;
}

void startAfresh() {
    std::filesystem::remove_all(kWork);
}

Names presetsFound() {
    Names names;
    for (const settings::CameraPresetFile& file : settings::cameraPresetsOf(kUserData)) {
        names.push_back(file.file);
    }
    return names;
}

void cameraPresetsAreFoundInEveryKindOfZip() {
    const std::string mine = preset("Mine");
    const std::pair<ZipFiles, std::string> zips[] = {
        {{{"mine.toml", mine}}, "camera/mine/mine.toml"},
        {{{"mine.toml", mine}, {"readme.txt", "x"}, {"shot.png", kPng}}, "camera/mine/mine.toml"},
        {{{"camera/mine.toml", mine}}, "camera/mine/mine.toml"},
        {{{"Camera/mine.toml", mine}, {"readme.txt", "x"}}, "camera/mine/mine.toml"},
        {{{"camera/cams/mine.toml", mine}}, "camera/cams/mine.toml"},
        {{{"My cameras/mine.toml", mine}}, "camera/mine/mine.toml"},
        {{{"My cameras/mine.toml", mine}, {"readme.txt", "x"}}, "camera/mine/mine.toml"},
        {{{"mods/ui/camera/mine.toml", mine}}, "camera/mine/mine.toml"},
        {{{"mods/ui/camera/mine.toml", mine}, {"readme.txt", "x"}}, "camera/mine/mine.toml"},
        {{{"Mods/UI/Camera/cams/mine.toml", mine}}, "camera/cams/mine.toml"},
        {{{"mods/ui/camera/cams/cams/mine.toml", mine}}, "camera/cams/mine.toml"},
        {{{"mods/ui/some-mod/camera/cams/mine.toml", mine}}, "camera/cams/mine.toml"},
        {{{"a/b/mods/ui/camera/cams/mine.toml", mine}}, "camera/cams/mine.toml"},
        {{{"mods/camera/mine.toml", mine}}, "camera/mine/mine.toml"},
        {{{"ui/camera/mine.toml", mine}}, "camera/mine/mine.toml"},
        {{{"ReTricky/mods/ui/camera/mine.toml", mine}}, "camera/mine/mine.toml"},
        {{{"ReTricky/mods/ui/camera/mine.toml", mine}, {"readme.txt", "x"}},
         "camera/mine/mine.toml"},
        {{{"ReTricky/mods/ui/camera/mine.toml", mine}, {"OpenTricky/other.toml", mine}},
         "camera/mine/mine.toml"},
        {{{"My cameras/ReTricky/mine.toml", mine}, {"My cameras/OpenTricky/x.txt", "x"}},
         "camera/mine/mine.toml"},
        {{{"__MACOSX/mods/x", "x"}, {"mods/ui/camera/cams/mine.toml", mine}},
         "camera/cams/mine.toml"},
        // With other folders it stays together, and works there.
        {{{"camera/cams/mine.toml", mine}, {"other/x.dat", "x"}}, "mod/camera/cams/mine.toml"},
    };
    for (const auto& [files, place] : zips) {
        startAfresh();
        CHECK_EQUAL(install("mod", files), std::string());
        CHECK_EQUAL(presetsFound() == Names{place}, true);
        CHECK(settings::titlePicturesOf(kUserData).empty());
        CHECK(settings::readCameraPreset(settings::cameraPresetFile(kUserData, place)).preset);

        // The settings screen and F1 offer it, and the choice is kept in the settings file.
        settings::GameSettings values;
        values.cameraPreset = place;
        CHECK(settings::gameSettingsFromText(values.fileText()).settings == values);
        const auto list = settings::describeSettings(settings::findPlayersFiles(kUserData));
        const auto setting =
            std::ranges::find(list, std::string("Camera Presets"), &settings::Setting::name);
        CHECK_EQUAL(setting->choices.size(), std::size_t{2});
        CHECK_EQUAL(setting->choices.back().label, std::string("Mine"));
        CHECK_EQUAL(setting->read(values), place);

        // The Mods screen shows it once, as a preset, and switches it.
        ModList mods(kUserData);
        mods.refresh({});
        mods.chooseTab("ui");
        CHECK_EQUAL(mods.rows().size(), std::size_t{1});
        CHECK_EQUAL(mods.rows()[0].title, std::string("Mine"));
        CHECK_EQUAL(mods.rows()[0].details, std::string("by Me"));
        CHECK(mods.rows()[0].on); // It can be chosen without another step.
        mods.toggle(0);
        CHECK(presetsFound().empty());
        mods.toggle(0);
        CHECK(presetsFound() == Names{place});
    }
}

void titleScreensAreFoundInEveryKindOfZip() {
    const std::pair<ZipFiles, std::string> zips[] = {
        {{{"snow.png", kPng}}, "mod/snow.png"},
        {{{"snow.png", kPng}, {"readme.txt", "x"}, {"preview.png", kPng}}, "mod/snow.png"},
        {{{"title/snow.png", kPng}}, "title/mod/snow.png"},
        {{{"title/snow.PNG", kPng}, {"readme.txt", "x"}}, "title/mod/snow.PNG"},
        {{{"My title/snow.png", kPng}}, "mod/snow.png"},
        {{{"mods/ui/title/snow.png", kPng}}, "title/mod/snow.png"},
        {{{"ui/title/snow.png", kPng}}, "title/mod/snow.png"},
        {{{"ReTricky/mods/ui/title/snow.png", kPng}}, "title/mod/snow.png"},
    };
    for (const auto& [files, place] : zips) {
        startAfresh();
        CHECK_EQUAL(install("mod", files), std::string());
        CHECK_EQUAL(settings::titlePicturesOf(kUserData) == Names{place}, true);
        CHECK(std::filesystem::exists(settings::titlePictureFile(kUserData, place)));
        CHECK(presetsFound().empty());

        ModList mods(kUserData);
        mods.refresh({});
        mods.chooseTab("ui");
        CHECK_EQUAL(mods.rows().size(), std::size_t{1});
        CHECK_EQUAL(mods.rows()[0].title, std::string("mod"));
        CHECK_EQUAL(mods.rows()[0].picture, "ui/" + place);
        CHECK(!mods.rows()[0].broken);
    }
}

void oneZipCanHaveBoth() {
    startAfresh();
    CHECK_EQUAL(install("mod", {{"mods/ui/camera/a.toml", preset("A")},
                                {"mods/ui/camera/b.toml", preset("B")},
                                {"mods/ui/title/snow.png", kPng}}),
                std::string());
    CHECK_EQUAL(presetsFound() == Names({"camera/mod/a.toml", "camera/mod/b.toml"}), true);
    CHECK_EQUAL(settings::titlePicturesOf(kUserData) == Names{"title/mod/snow.png"}, true);
}

void picturesOfTexturePackagesAreNotTitleScreens() {
    const std::string about = R"({"title": "Menus", "files": [{}]})";
    const ZipFiles zips[] = {
        {{"texture.json", about}, {"menu.png", kPng}},
        {{"texture.json", about}, {"title/logo.png", kPng}},
        {{"Menus/texture.json", about}, {"Menus/title/logo.png", kPng}},
        {{"textures/menu.png", kPng}, {"readme.txt", "x"}, {"other/menu.png", kPng}},
        {{"0123456789abcdef.png", kPng}, {"readme.txt", "x"}},
        {{"preview.png", kPng}, {"readme.txt", "x"}},
    };
    for (const ZipFiles& files : zips) {
        startAfresh();
        CHECK_EQUAL(install("mod", files), std::string());
        CHECK(settings::titlePicturesOf(kUserData).empty());
        ModList mods(kUserData);
        mods.refresh({});
        mods.chooseTab("ui");
        CHECK_EQUAL(mods.rows().size(), std::size_t{1}); // As a package.
    }
}

void theSameNamesInTwoModsAreBothThere() {
    startAfresh();
    for (const char* mod : {"one", "two"}) {
        install(mod, {{"camera/mine.toml", preset("Mine")}, {"title/titlescreen.png", kPng}});
    }
    std::filesystem::create_directories(kUi / "camera");
    std::ofstream(kUi / "camera/mine.toml") << preset("Mine");
    CHECK_EQUAL(presetsFound() ==
                    Names({"mine.toml", "camera/mine/mine.toml", "camera/two/mine.toml"}),
                true);

    for (const settings::Setting& setting :
         settings::describeSettings(settings::findPlayersFiles(kUserData))) {
        Names labels;
        for (const settings::Choice& choice : setting.choices) {
            labels.push_back(choice.label);
        }
        if (setting.name == "Camera Presets") {
            CHECK(labels == Names({"SSX Tricky", "Mine", "Mine 2", "Mine 3"}));
        } else if (setting.name == "Title Screen Artwork") {
            CHECK(labels == Names({"Off", "ReTricky", "one", "two"}));
        }
    }

    ModList mods(kUserData);
    settings::GameSettings values;
    values.cameraPreset = "camera/two/mine.toml";
    mods.refresh(values);
    mods.chooseTab("ui");
    CHECK_EQUAL(mods.rows().size(), std::size_t{5});
    CHECK(mods.rows()[2].on && mods.rows()[3].on && mods.rows()[4].on);
    CHECK_EQUAL(mods.rows()[4].turn, std::string("In use"));
    CHECK_EQUAL(mods.rows()[4].details, std::string("by Me, in camera/two/mine.toml"));

    // Title screens of two mods can take turns.
    mods.highlight(0);
    mods.highlight(1);
    CHECK(mods.setRotation());
    CHECK(settings::findPlayersFiles(kUserData).hasTitleRotation);
    CHECK_EQUAL(
        mods.summary(),
        std::string("2 title screens take turns. Next: one. Cameras: Mine, 3 to choose from"));
}

void aModThatIsTakenAwayLeavesTheGamesCameras() {
    startAfresh();
    install("mod", {{"camera/mine.toml", preset("Mine")}});
    settings::GameSettings values;
    values.cameraPreset = "camera/mine/mine.toml";
    CHECK(presetsFound() == Names{values.cameraPreset});
    std::filesystem::remove_all(kUi / "camera/mine");
    CHECK_EQUAL(ModPlaces(kPlaces).find("mod", kMods),
                std::string()); // It can be downloaded again.
    CHECK(presetsFound().empty());
    CHECK(!settings::readCameraPreset(settings::cameraPresetFile(kUserData, values.cameraPreset))
               .preset);
}

void nothingLandsOutsideTheModsFolder() {
    startAfresh();
    install("mod", {{"camera/mine.toml", preset("Mine")}, {"../../../outside.toml", "x"}});
    install("mod2", {{"../outside.toml", "x"}});
    for (const auto& entry : std::filesystem::recursive_directory_iterator(kWork)) {
        const std::string place = entry.path().lexically_relative(kWork).generic_string();
        const bool isAllowed = place == "mods" || place == "mods/ui" || place == "user-data" ||
                               place == "mods/ui/camera" || place.starts_with("mods/ui/mod") ||
                               place.starts_with("mods/ui/camera/mine") ||
                               // Linux's unzip leaves the ".." out, and goes on.
                               place.starts_with("mods/ui/camera/outside") ||
                               place == "user-data/community-mods.txt" ||
                               place.starts_with("user-data/download");
        CHECK(isAllowed);
    }
}

void aDamagedZipIsRefused() {
    startAfresh();
    const std::filesystem::path work = kUserData / "download";
    std::filesystem::create_directories(work / "unpacked");
    std::ofstream(work / "download.zip") << "not a zip";
    const std::atomic<bool> stopping = false;
    ModPlaces places(kPlaces);
    CHECK(!unpackMod(work / "download.zip", work / "unpacked", kMods, "ui", "mod", places, stopping)
               .empty());
    CHECK(!std::filesystem::exists(kMods));
}

const std::string kAbout = R"({"title": "Mine", "version": "1.0", "preview": "preview.png"})";

// The one row of the Mods screen's UI tab.
ModList::Row onlyRow() {
    ModList mods(kUserData);
    mods.refresh({});
    mods.chooseTab("ui");
    CHECK_EQUAL(mods.rows().size(), std::size_t{1});
    return mods.rows().empty() ? ModList::Row{} : mods.rows().front();
}

void aPresetWithItsPreviewGoesWhereItBelongs() {
    const Names expected = {"ui/camera/ssx-2000/preview.png", "ui/camera/ssx-2000/ssx-2000.toml",
                            "ui/camera/ssx-2000/texture.json"};
    for (const std::string folder :
         {"mods/ui/camera/ssx-2000/", "camera/ssx-2000/", "ui/camera/ssx-2000/", "ssx-2000/", "",
          "SSX/mods/ui/camera/ssx-2000/", "mods/ui/ssx-2000-camera-preset/camera/ssx-2000/"}) {
        startAfresh();
        const ZipFiles files = {{folder + "preview.png", kPng},
                                {folder + "ssx-2000.toml", preset("SSX (2000)")},
                                {folder + "texture.json", kAbout}};
        CHECK_EQUAL(install("ssx-2000-camera-preset", files), std::string());
        CHECK(filesInMods() == expected);
        CHECK(settings::titlePicturesOf(kUserData).empty());

        const ModList::Row row = onlyRow();
        CHECK_EQUAL(row.heading, std::string("Camera presets"));
        CHECK_EQUAL(row.title, std::string("SSX (2000)"));
        CHECK_EQUAL(row.details, std::string("v1.0 by Me"));
        CHECK_EQUAL(row.picture, std::string("ui/camera/ssx-2000/preview.png"));
        CHECK(!row.broken);

        // The Community page finds it there.
        CHECK_EQUAL(ModPlaces(kPlaces).find("ssx-2000-camera-preset", kMods),
                    std::string("ui/camera/ssx-2000"));
    }
}

void filesOnTheWayGoAlong() {
    startAfresh();
    install("mod", {{"preview.png", "outer"},
                    {"readme.txt", "x"},
                    {"mods/texture.json", kAbout},
                    {"mods/ui/camera/cams/mine.toml", preset("Mine")}});
    CHECK(filesInMods() == Names({"ui/camera/cams/mine.toml", "ui/camera/cams/preview.png",
                                  "ui/camera/cams/readme.txt", "ui/camera/cams/texture.json"}));
    startAfresh();
    install("mod", {{"preview.png", "outer"},
                    {"mods/ui/camera/cams/preview.png", "its own"},
                    {"mods/ui/camera/cams/mine.toml", preset("Mine")}});
    CHECK_EQUAL(textIn(kUi / "camera/cams/preview.png"), std::string("its own"));
}

void eachPartGoesToItsOwnFolder() {
    startAfresh();
    const std::string package = R"({"title": "One", "files": [{}]})";
    CHECK_EQUAL(install("mod", {{"mods/boards/one/texture.json", package},
                                {"mods/boards/two/texture.json", package},
                                {"mods/skins/texture.json", package},
                                {"mods/skins/pictures/a.png", kPng},
                                {"mods/maps/hill/custom.big", "x"},
                                {"mods/music/song.mp3", "x"},
                                {"mods/ui/camera/cams/mine.toml", preset("Mine")},
                                {"mods/ui/title/snow.png", kPng},
                                {"mods/ui/hud/texture.json", package},
                                {"mods/ui/letters/mine/large.png", kPng}}),
                std::string());
    CHECK(filesInMods() ==
          Names({"boards/one/texture.json", "boards/two/texture.json", "maps/hill/custom.big",
                 "music/mod/song.mp3", "skins/mod/pictures/a.png", "skins/mod/texture.json",
                 "ui/camera/cams/mine.toml", "ui/hud/texture.json", "ui/letters/mine/large.png",
                 "ui/title/mod/snow.png"}));
}

void otherKindsKeepTheirPlace() {
    const std::string package = R"({"title": "One", "files": [{}]})";
    for (const std::string folder : {"", "one/", "mods/boards/", "boards/", "ReTricky/one/"}) {
        startAfresh();
        install("mod", {{folder + "texture.json", package}, {folder + "pictures/a.png", kPng}},
                "boards");
        CHECK(filesInMods() == Names({"boards/mod/pictures/a.png", "boards/mod/texture.json"}));
    }
    startAfresh();
    install("mod", {{"custom.big", "x"}, {"Slopesmith.json", "{}"}}, "maps");
    CHECK(filesInMods() == Names({"maps/mod/Slopesmith.json", "maps/mod/custom.big"}));
    startAfresh();
    install("mod", {{"Album/disc 1/a.mp3", "x"}, {"Album/disc 2/b.mp3", "x"}}, "music");
    CHECK(filesInMods() == Names({"music/mod/disc 1/a.mp3", "music/mod/disc 2/b.mp3"}));
}

void whatIsThereIsNeverReplaced() {
    startAfresh();
    addFile("ui/camera/cams/mine.toml", "the player's own");
    const ZipFiles files = {{"mods/ui/camera/cams/mine.toml", preset("Mine")}};
    install("mod", files);
    install("mod", files);
    CHECK(filesInMods() == Names({"ui/camera/cams/mine.toml", "ui/camera/mod-3/mine.toml",
                                  "ui/camera/mod/mine.toml"}));
    CHECK_EQUAL(textIn(kUi / "camera/cams/mine.toml"), std::string("the player's own"));
}

void presetsThatLieTooDeepAreMoved() {
    startAfresh();
    const std::string nested = "ui/ssx-2000-camera-preset/camera/ssx-2000/";
    addFile(nested + "ssx-2000.toml", preset("SSX (2000)"));
    addFile(nested + "preview.png", kPng);
    addFile(nested + "texture.json", kAbout);

    // It works there too.
    CHECK_EQUAL(onlyRow().title, std::string("SSX (2000)"));
    CHECK_EQUAL(onlyRow().picture, nested + "preview.png");

    const std::vector<MovedPreset> moved = moveNestedPresets(kMods);
    CHECK_EQUAL(moved.size(), std::size_t{1});
    CHECK_EQUAL(moved.at(0).mod, std::string("ssx-2000-camera-preset"));
    CHECK_EQUAL(moved.at(0).from, std::string("ssx-2000-camera-preset/camera/ssx-2000"));
    CHECK_EQUAL(moved.at(0).to, std::string("camera/ssx-2000"));
    CHECK(filesInMods() ==
          Names({"ui/camera/ssx-2000/preview.png", "ui/camera/ssx-2000/ssx-2000.toml",
                 "ui/camera/ssx-2000/texture.json"}));
    CHECK(!std::filesystem::exists(kUi / "ssx-2000-camera-preset"));
    CHECK_EQUAL(onlyRow().picture, std::string("ui/camera/ssx-2000/preview.png"));
    CHECK(moveNestedPresets(kMods).empty());
}

void onlyWhatIsClearIsMoved() {
    startAfresh();
    addFile("ui/camera/taken/mine.toml", "the player's own");
    addFile("ui/a/camera/taken/mine.toml", preset("A"));
    addFile("ui/b/camera/one/mine.toml", preset("B"));
    addFile("ui/b/readme.txt", "x");
    addFile("ui/c/camera/one/mine.toml", preset("C"));
    addFile("ui/c/title/snow.png", kPng);
    addFile("ui/d/camera/mine.toml", preset("D"));
    addFile("ui/e/camera/no preset/x.txt", "x");
    const Names before = filesInMods();
    CHECK(moveNestedPresets(kMods).empty());
    CHECK(filesInMods() == before);
    CHECK(moveNestedPresets(kWork / "nowhere").empty());
}

void onlyItsOwnFolderHasThePreviewOfAPreset() {
    startAfresh();
    addFile("ui/camera/mine.toml", preset("Mine"));
    addFile("ui/camera/preview.png", kPng);
    CHECK_EQUAL(onlyRow().picture, std::string());

    // A preview is no title screen, wherever it is.
    addFile("ui/title/preview.png", kPng);
    addFile("ui/title/snow/Preview.png", kPng);
    CHECK(settings::titlePicturesOf(kUserData).empty());

    // A picture outside the folder is not shown.
    startAfresh();
    addFile("ui/camera/cams/mine.toml", preset("Mine"));
    addFile("ui/camera/cams/texture.json", R"({"preview": "../other.png"})");
    addFile("ui/camera/other.png", kPng);
    CHECK_EQUAL(onlyRow().picture, std::string());
}

void placesAreRemembered() {
    startAfresh();
    std::filesystem::create_directories(kUserData);
    std::ofstream(kPlaces) << "# About this\nbad = ../../outside\nbad = /x\nnonsense\n";
    ModPlaces places(kPlaces);
    CHECK_EQUAL(places.find("bad", kMods), std::string());
    addFile("ui/camera/cams/mine.toml", preset("Mine"));
    CHECK(places.set("mod", {"boards/gone", "ui/camera/cams"}));
    CHECK_EQUAL(ModPlaces(kPlaces).find("mod", kMods), std::string("ui/camera/cams"));
}

} // namespace

int main() {
    RUN_TEST(aPresetWithItsPreviewGoesWhereItBelongs);
    RUN_TEST(filesOnTheWayGoAlong);
    RUN_TEST(eachPartGoesToItsOwnFolder);
    RUN_TEST(otherKindsKeepTheirPlace);
    RUN_TEST(whatIsThereIsNeverReplaced);
    RUN_TEST(presetsThatLieTooDeepAreMoved);
    RUN_TEST(onlyWhatIsClearIsMoved);
    RUN_TEST(onlyItsOwnFolderHasThePreviewOfAPreset);
    RUN_TEST(placesAreRemembered);
    RUN_TEST(cameraPresetsAreFoundInEveryKindOfZip);
    RUN_TEST(titleScreensAreFoundInEveryKindOfZip);
    RUN_TEST(oneZipCanHaveBoth);
    RUN_TEST(picturesOfTexturePackagesAreNotTitleScreens);
    RUN_TEST(theSameNamesInTwoModsAreBothThere);
    RUN_TEST(aModThatIsTakenAwayLeavesTheGamesCameras);
    RUN_TEST(nothingLandsOutsideTheModsFolder);
    RUN_TEST(aDamagedZipIsRefused);
    startAfresh();
    return simple_test::finish();
}
