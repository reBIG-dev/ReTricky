// Unpacks zips as people make them, and checks that the settings and the Mods screen find the
// camera presets and title screens in them, where the installer puts them.

#include "mod_installer.h"
#include "mod_list.h"

#include "retricky/settings/players_files.h"
#include "retricky/settings/setting_list.h"

#include "simple_test.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

using namespace retricky::launcher;
namespace settings = retricky::settings;

namespace {

const std::filesystem::path kWork =
    std::filesystem::temp_directory_path() / "retricky-mod-installer-test";
const std::filesystem::path kUserData = kWork / "user-data";
const std::filesystem::path kUi = kWork / "mods/ui";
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
std::string install(const std::string& mod, const ZipFiles& files) {
    const std::filesystem::path work = kUserData / "download";
    std::filesystem::remove_all(work);
    std::filesystem::create_directories(work / "unpacked");
    writeZip(work / "download.zip", files);
    const std::atomic<bool> stopping = false;
    return unpackMod(work / "download.zip", work / "unpacked", kUi / mod, stopping);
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
        {{{"mine.toml", mine}}, "mod/mine.toml"},
        {{{"mine.toml", mine}, {"readme.txt", "x"}, {"shot.png", kPng}}, "mod/mine.toml"},
        {{{"camera/mine.toml", mine}}, "mod/camera/mine.toml"},
        {{{"Camera/mine.toml", mine}, {"readme.txt", "x"}}, "mod/Camera/mine.toml"},
        {{{"My cameras/mine.toml", mine}}, "mod/mine.toml"},
        {{{"My cameras/mine.toml", mine}, {"readme.txt", "x"}}, "mod/My cameras/mine.toml"},
        {{{"mods/ui/camera/mine.toml", mine}}, "mod/camera/mine.toml"},
        {{{"mods/ui/camera/mine.toml", mine}, {"readme.txt", "x"}}, "mod/mods/ui/camera/mine.toml"},
        {{{"ui/camera/mine.toml", mine}}, "mod/camera/mine.toml"},
        {{{"ReTricky/mods/ui/camera/mine.toml", mine}}, "mod/ui/camera/mine.toml"},
        {{{"ReTricky/mods/ui/camera/mine.toml", mine}, {"readme.txt", "x"}},
         "mod/ui/camera/mine.toml"},
        {{{"ReTricky/mods/ui/camera/mine.toml", mine}, {"OpenTricky/other.toml", mine}},
         "mod/ui/camera/mine.toml"},
        {{{"My cameras/ReTricky/mine.toml", mine}, {"My cameras/OpenTricky/x.txt", "x"}},
         "mod/mine.toml"},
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
        mods.toggle(0);
        CHECK_EQUAL(mods.inSettings().cameraPreset, place);
        mods.toggle(0);
        CHECK_EQUAL(mods.inSettings().cameraPreset, std::string());
    }
}

void titleScreensAreFoundInEveryKindOfZip() {
    const std::pair<ZipFiles, std::string> zips[] = {
        {{{"snow.png", kPng}}, "mod/snow.png"},
        {{{"snow.png", kPng}, {"readme.txt", "x"}, {"preview.png", kPng}}, "mod/snow.png"},
        {{{"title/snow.png", kPng}}, "mod/title/snow.png"},
        {{{"title/snow.PNG", kPng}, {"readme.txt", "x"}}, "mod/title/snow.PNG"},
        {{{"My title/snow.png", kPng}}, "mod/snow.png"},
        {{{"mods/ui/title/snow.png", kPng}}, "mod/title/snow.png"},
        {{{"ui/title/snow.png", kPng}}, "mod/title/snow.png"},
        {{{"ReTricky/mods/ui/title/snow.png", kPng}}, "mod/ui/title/snow.png"},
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
    CHECK_EQUAL(presetsFound() == Names({"mod/camera/a.toml", "mod/camera/b.toml"}), true);
    CHECK_EQUAL(settings::titlePicturesOf(kUserData) == Names{"mod/title/snow.png"}, true);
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
                    Names({"mine.toml", "one/camera/mine.toml", "two/camera/mine.toml"}),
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
    values.cameraPreset = "two/camera/mine.toml";
    mods.refresh(values);
    mods.chooseTab("ui");
    CHECK_EQUAL(mods.rows().size(), std::size_t{5});
    CHECK(!mods.rows()[2].on && !mods.rows()[3].on && mods.rows()[4].on);
    CHECK_EQUAL(mods.rows()[4].details, std::string("by Me, in two/camera/mine.toml"));

    // Title screens of two mods can take turns.
    mods.highlight(0);
    mods.highlight(1);
    CHECK(mods.setRotation());
    CHECK(settings::findPlayersFiles(kUserData).hasTitleRotation);
    CHECK_EQUAL(mods.summary(),
                std::string("2 title screens take turns. Next: one. Cameras: Mine"));
}

void aModThatIsTakenAwayLeavesTheGamesCameras() {
    startAfresh();
    install("mod", {{"camera/mine.toml", preset("Mine")}});
    settings::GameSettings values;
    values.cameraPreset = "mod/camera/mine.toml";
    std::filesystem::remove_all(kUi / "mod");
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
                               place.starts_with("mods/ui/mod") ||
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
    CHECK(!unpackMod(work / "download.zip", work / "unpacked", kUi / "mod", stopping).empty());
    CHECK(!std::filesystem::exists(kUi / "mod"));
}

} // namespace

int main() {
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
