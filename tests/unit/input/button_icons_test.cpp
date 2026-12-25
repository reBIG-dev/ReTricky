#include "retricky/input/button_icons.h"

#include "simple_test.h"

#include <filesystem>
#include <fstream>
#include <string>

using namespace retricky;

namespace {

const std::filesystem::path kFolder =
    std::filesystem::temp_directory_path() / "retricky_button_icons_test";

std::string littleEndian(unsigned value) {
    std::string bytes;
    for (int i = 0; i < 4; ++i) {
        bytes += static_cast<char>(value >> (8 * i) & 0xFF);
    }
    return bytes;
}

// A texture file like the game's, with every pixel of its sheet red.
void writeGameSheet() {
    std::string file = "SHPX" + littleEndian(0) + littleEndian(1) + "G295";
    file += "hud1" + littleEndian(24);
    file += littleEndian(0x7D) + littleEndian(256 << 16 | 256) + littleEndian(0) + littleEndian(0);
    for (int i = 0; i < 256 * 256; ++i) {
        file += littleEndian(0xFFFF0000);
    }
    const std::filesystem::path folder = kFolder / "game-data" / "data" / "textures";
    std::filesystem::create_directories(folder);
    std::ofstream(folder / "hudtrick.xsh", std::ios::binary) << file;
}

void writeIcon(const std::string& folder, const std::string& name, Uint8 green) {
    std::filesystem::create_directories(kFolder / "icons" / folder);
    SDL_Surface* picture = SDL_CreateSurface(8, 8, SDL_PIXELFORMAT_RGBA32);
    SDL_FillSurfaceRect(picture, nullptr, SDL_MapSurfaceRGBA(picture, 0, green, 0, 255));
    SDL_SavePNG(picture, (kFolder / "icons" / folder / (name + ".png")).string().c_str());
    SDL_DestroySurface(picture);
}

SDL_Color colourOf(SDL_Surface* picture) {
    SDL_Color colour{};
    if (picture != nullptr) {
        SDL_ReadSurfacePixel(picture, 1, 1, &colour.r, &colour.g, &colour.b, &colour.a);
    }
    return colour;
}

} // namespace

void withoutAnyPicturesThereAreNone() {
    input::ButtonIcons icons(kFolder / "nowhere", kFolder / "nothing");
    CHECK(icons.picture("xbox", "a") == nullptr);
}

void everyControlHasAPictureInTheGame() {
    input::ButtonIcons icons(kFolder / "game-data", kFolder / "nothing");
    for (const auto& control : settings::describeControls()) {
        CHECK_EQUAL(int{colourOf(icons.picture("ps2", input::iconName(control.control))).r}, 255);
    }
    CHECK(icons.picture("ps2", "no such button") == nullptr);
}

void aProfilesOwnPictureComesFirst() {
    writeIcon("ps2", "cross", 100);
    writeIcon("xbox", "a", 200);
    writeIcon("xbox", "b", 200);
    input::ButtonIcons icons(kFolder / "game-data", kFolder / "icons");
    CHECK_EQUAL(int{colourOf(icons.picture("ps2", "a")).g}, 100);
    CHECK_EQUAL(int{colourOf(icons.picture("ps2", "b")).g}, 200); // The Xbox's.
    CHECK_EQUAL(int{colourOf(icons.picture("ps2", "x")).r}, 255); // The game's.
}

void aPictureCanBeAskedForWithoutTheXboxsInstead() {
    input::ButtonIcons icons(kFolder / "game-data", kFolder / "icons");
    CHECK_EQUAL(int{colourOf(icons.ownPicture("ps2", "a")).g}, 100);
    CHECK(icons.ownPicture("gamecube", "b") == nullptr);
    CHECK(icons.ownPicture("ps2", "controller") == nullptr);
}

void aFolderCanNameItsPicturesAfterItsOwnButtons() {
    writeIcon("gamecubeALT", "x", 50);
    writeIcon("gamecubeALT", "b", 60);
    writeIcon("gamecubeALT", "right_shoulder", 70);
    writeIcon("xbox360", "LB", 80);
    input::ButtonIcons icons(kFolder / "game-data", kFolder / "icons");
    CHECK_EQUAL(int{colourOf(icons.picture("gamecube_alt", "b")).g}, 50);
    CHECK_EQUAL(int{colourOf(icons.picture("gamecube_alt", "x")).g}, 60);
    CHECK_EQUAL(int{colourOf(icons.picture("gamecube_alt", "black")).g}, 70);
    CHECK_EQUAL(int{colourOf(icons.picture("xbox360", "white")).g}, 80);
}

void anAltProfileFallsBackOnTheOther() {
    writeIcon("gamecubeOG", "dpad", 90);
    input::ButtonIcons icons(kFolder / "game-data", kFolder / "icons");
    CHECK_EQUAL(int{colourOf(icons.ownPicture("gamecube_alt", "dpad")).g}, 90);
    CHECK(icons.ownPicture("gamecube_alt", "start") == nullptr);
}

void aStickCanHaveAPictureForEachDirection() {
    writeIcon("gamecubeALT", "c_stick_up", 110);
    input::ButtonIcons icons(kFolder / "game-data", kFolder / "icons");
    using settings::Control;
    CHECK_EQUAL(icons.nameFor("gamecube_alt", Control::kRightStickUp),
                std::string("right_stick_up"));
    CHECK_EQUAL(icons.nameFor("gamecube_alt", Control::kRightStickDown),
                std::string("right_stick"));
}

void emptyEdgesAreCutOff() {
    SDL_Surface* picture = SDL_CreateSurface(20, 20, SDL_PIXELFORMAT_RGBA32);
    const SDL_Rect button = {4, 6, 10, 8};
    SDL_FillSurfaceRect(picture, &button, SDL_MapSurfaceRGBA(picture, 0, 120, 0, 255));
    for (const char* name : {"start", "controller"}) {
        SDL_SavePNG(picture,
                    (kFolder / "icons" / "ps2" / (std::string(name) + ".png")).string().c_str());
    }
    SDL_DestroySurface(picture);

    input::ButtonIcons icons(kFolder / "game-data", kFolder / "icons");
    CHECK_EQUAL(icons.picture("ps2", "start")->w, 10);
    CHECK_EQUAL(icons.picture("ps2", "start")->h, 8);
    CHECK_EQUAL(int{colourOf(icons.picture("ps2", "start")).g}, 120);
    CHECK_EQUAL(icons.picture("ps2", "controller")->w, 20);
}

int main() {
    std::filesystem::remove_all(kFolder);
    writeGameSheet();
    RUN_TEST(withoutAnyPicturesThereAreNone);
    RUN_TEST(everyControlHasAPictureInTheGame);
    RUN_TEST(aProfilesOwnPictureComesFirst);
    RUN_TEST(aPictureCanBeAskedForWithoutTheXboxsInstead);
    RUN_TEST(aFolderCanNameItsPicturesAfterItsOwnButtons);
    RUN_TEST(anAltProfileFallsBackOnTheOther);
    RUN_TEST(emptyEdgesAreCutOff);
    RUN_TEST(aStickCanHaveAPictureForEachDirection);
    std::filesystem::remove_all(kFolder);
    return simple_test::finish();
}
