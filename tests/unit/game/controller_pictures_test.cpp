#include "controller_pictures.h"

#include "simple_test.h"

#include <SDL3/SDL.h>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

using namespace controller_pictures;

namespace {

const std::filesystem::path kFolder =
    std::filesystem::temp_directory_path() / "retricky_controller_pictures_test";

constexpr std::uint32_t kSheetSize = 256;
constexpr std::uint32_t kRed = 0xFF0000FF; // As stored: red first, alpha last.
constexpr std::uint32_t kGreen = 0xFF00FF00;

void writeGreenIcon(const std::string& profile, const std::string& name, int width = 32,
                    int height = 32) {
    std::filesystem::create_directories(kFolder / profile);
    SDL_Surface* picture = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
    SDL_FillSurfaceRect(picture, nullptr, SDL_MapSurfaceRGBA(picture, 0, 255, 0, 255));
    SDL_SavePNG(picture, (kFolder / profile / (name + ".png")).string().c_str());
    SDL_DestroySurface(picture);
}

std::string littleEndian(std::uint32_t value) {
    std::string bytes;
    for (int i = 0; i < 4; ++i) {
        bytes += static_cast<char>(value >> (8 * i) & 0xFF);
    }
    return bytes;
}

// The game's texture with the Xbox controller, all of it green.
void writeGameController() {
    std::string file = "SHPX" + littleEndian(0) + littleEndian(1) + "G295";
    file += "hud1" + littleEndian(24);
    file += littleEndian(0x7D) + littleEndian(256 << 16 | 256) + littleEndian(0) + littleEndian(0);
    for (int i = 0; i < 256 * 256; ++i) {
        file += littleEndian(kGreen);
    }
    std::filesystem::create_directories(kFolder / "data" / "textures");
    std::ofstream(kFolder / "data" / "textures" / "hudtrick.xsh", std::ios::binary) << file;
}

// A sheet that is all red, the size it is to become.
game_window::TextureImage redSheet() {
    game_window::TextureImage image;
    image.width = kSheetSize * kEnlarged;
    image.height = kSheetSize * kEnlarged;
    image.levels = kLevels;
    image.pixels.assign(kSheetSize * kSheetSize, kRed);
    return image;
}

// The pixel in the middle of one of the game's.
std::uint32_t pixelAt(const game_window::TextureImage& image, std::uint32_t x, std::uint32_t y) {
    return image
        .pixels[(y * kEnlarged + kEnlarged / 2) * image.width + x * kEnlarged + kEnlarged / 2];
}

Area square(float middleX, float middleY, float size) {
    return {middleX - size / 2, middleY - size / 2, middleX + size / 2, middleY + size / 2};
}

} // namespace

void onlyTheGamesSheetsAreRecognised() {
    CHECK(sheetWithHash(0x0D4CDAE8EF7BEF83ull) == Sheet::kMenus);
    CHECK(!sheetWithHash(12345));
}

void aControllerWithoutPicturesChangesNothing() {
    setProfile("xbox360");
    CHECK(!hasPictures());
    const Point move = markMove(square(0.9f, 0.5f, 0.05f), square(181, 85, 20));
    CHECK_EQUAL(move.x, 0.0f);
}

// It gets new lines where the game has lines to its buttons, and stays as it is
// elsewhere.
void theXboxControllerIsOnlyDrawnWithNewLines() {
    setProfile("xbox");
    CHECK(isRedrawn(Sheet::kMenus));
    CHECK(isRedrawn(Sheet::kLoading));
    CHECK(isRedrawn(Sheet::kBasicControls));
    CHECK(!isRedrawn(Sheet::kRace));
    game_window::TextureImage image = redSheet();
    redraw(Sheet::kMenus, image, kEnlarged);
    CHECK_EQUAL(pixelAt(image, 100, 60), kGreen);
    setProfile("ps2");
    CHECK(isRedrawn(Sheet::kRace));
}

// The controllers here are all green. The game's lines and controller are gone, and
// there are new lines.
void aControllerWithoutAScreenOfItsOwnGoesOnTheGames() {
    for (const char* profile : {"ps2", "gamecube_alt", "switch"}) {
        setProfile(profile);
        game_window::TextureImage image;
        image.width = image.height = 512 * kEnlarged;
        image.pixels.assign(std::size_t{512} * 512, kRed);
        redraw(Sheet::kBasicControls, image, kEnlarged);
        CHECK_EQUAL(pixelAt(image, 110, 330), kGreen);
        CHECK_EQUAL(pixelAt(image, 185, 168), 0xFFFFFFFF); // The line under "GRABS".
        CHECK_EQUAL(pixelAt(image, 50, 264), kRed);        // The text "TURNING".
        CHECK_EQUAL(pixelAt(image, 400, 300), kRed);
    }
}

void anotherChoiceIsNoticed() {
    const std::uint32_t before = choice();
    setProfile("ps2");
    CHECK(choice() != before);
    CHECK(hasPictures());
}

void onlyTheButtonsWithAPictureAreReplaced() {
    setProfile("switch");
    game_window::TextureImage image = redSheet();
    redraw(Sheet::kRace, image, kEnlarged);
    CHECK_EQUAL(image.pixels.size(), std::size_t{image.width} * image.height);
    CHECK_EQUAL(image.smallerLevels.size(), std::size_t{kLevels - 1});
    CHECK_EQUAL(image.smallerLevels[0].size(), image.pixels.size() / 4);
    CHECK_EQUAL(pixelAt(image, 66, 241), kGreen); // A.
    CHECK_EQUAL(pixelAt(image, 90, 241), kRed);   // B has no picture.
    CHECK_EQUAL(pixelAt(image, 100, 60), kRed);   // Something else entirely.
}

// The game shows the sheet from x = 156.5 as part of the right trigger's picture, so the
// left one's must end before that.
void theTriggersDoNotShowInEachOthersPlace() {
    setProfile("ps2");
    game_window::TextureImage image = redSheet();
    redraw(Sheet::kRace, image, kEnlarged);
    CHECK_EQUAL(pixelAt(image, 147, 199), kGreen);
    CHECK_EQUAL(pixelAt(image, 169, 199), kGreen);
    for (std::uint32_t x = 156 * kEnlarged; x < 158 * kEnlarged; ++x) {
        CHECK_EQUAL(image.pixels[std::size_t{199} * kEnlarged * image.width + x], 0u);
    }
}

void buttonsAreFoundWithTheirShape() {
    using Kind = Button::Kind;
    const Area white = {197.0f / 256, 236.0f / 256, 209.0f / 256, 253.0f / 256};
    const Area a = {57.0f / 256, 230.0f / 256, 75.0f / 256, 252.0f / 256};
    setProfile("ps2");
    const std::optional<Button> wide = buttonAt(Sheet::kRace, white, nullptr, false);
    CHECK(wide.has_value() && wide->kind == Kind::kShoulder && wide->redrawn);

    // A picture of 112 x 60, as wide as its place: 12 pixels.
    CHECK(std::abs(wide->seen.width() * 256 - 12) < 0.01f);
    CHECK(std::abs(wide->seen.height() * 256 - 12 * 60.0f / 112) < 0.01f);

    // Without a picture of its own, the Xbox's stays.
    const std::optional<Button> face = buttonAt(Sheet::kRace, a, nullptr, false);
    CHECK(face.has_value() && face->kind == Kind::kFace && !face->redrawn);
    CHECK(!buttonAt(Sheet::kLoading, white, nullptr, false).has_value());

    // On a sheet of the player's own, what is drawn there counts.
    auto own = std::make_shared<game_window::TextureImage>();
    own->width = own->height = 512;
    own->pixels.assign(std::size_t{512} * 512, 0);
    for (std::size_t y = 480; y < 490; ++y) {
        for (std::size_t x = 394; x < 414; ++x) {
            own->pixels[y * 512 + x] = kRed;
        }
    }

    const std::optional<Button> drawn = buttonAt(Sheet::kRace, white, own, true);
    CHECK(drawn.has_value() && drawn->redrawn);
    CHECK(std::abs(drawn->seen.width() * 256 - 10) < 0.01f);
    CHECK(std::abs(drawn->seen.height() * 256 - 5) < 0.01f);

    // The whole sheet is no button.
    CHECK(!buttonAt(Sheet::kRace, {0, 0, 1, 1}, nullptr, false).has_value());
}

void marksMoveToTheSameButton() {
    setProfile("ps2");
    // The controller fills 218 pixels of the screen, from (100, 50).
    const Point still = markMove({0, 0, 218.0f / 256, 170.0f / 256}, {100, 50, 318, 220});
    CHECK_EQUAL(still.x, 0.0f);
    // The Xbox's A is at (181, 85) on it. The PS2's Cross is near (172, 117).
    const Point move = markMove(square(0.96f, 0.6f, 0.05f), square(281, 135, 16));
    CHECK(std::abs(move.x + 9) < 4);
    CHECK(std::abs(move.y - 22) < 14);
    // Nothing is marked where there is no button.
    CHECK_EQUAL(markMove(square(0.96f, 0.6f, 0.05f), square(210, 70, 16)).y, 0.0f);
}

void aFaceButtonIsFoundFromAnother() {
    using retricky::settings::Control;
    for (const Sheet sheet : {Sheet::kRace, Sheet::kMenus}) {
        const Area b = {81.0f / 256, 230.0f / 256, 99.0f / 256, 252.0f / 256};
        const std::optional<Button> button = buttonAt(sheet, b, nullptr, false);
        CHECK(button.has_value() && button->face == Control::kB);
        const Point move = fromTo(sheet, Control::kB, Control::kY);
        const std::optional<Button> other =
            buttonAt(sheet, {b.left + move.x, b.top + move.y, b.right + move.x, b.bottom + move.y},
                     nullptr, false);
        CHECK(other.has_value() && other->face == Control::kY);
    }
    const Point nowhere = fromTo(Sheet::kLoading, Control::kB, Control::kY);
    CHECK_EQUAL(nowhere.x, 0.0f);
}

int main() {
    std::filesystem::remove_all(kFolder);
    writeGreenIcon("switch", "b"); // Its B is where the Xbox has A.
    writeGreenIcon("ps2", "controller");
    writeGreenIcon("gamecubeALT", "controller", 944, 664);
    writeGreenIcon("switch", "controller", 1216, 900);
    writeGreenIcon("ps2", "L1", 112, 60);
    writeGreenIcon("ps2", "L2", 112, 128);
    writeGreenIcon("ps2", "R2", 112, 128);
    writeGameController();
    setFolders(kFolder, kFolder);
    RUN_TEST(onlyTheGamesSheetsAreRecognised);
    RUN_TEST(aControllerWithoutPicturesChangesNothing);
    RUN_TEST(theXboxControllerIsOnlyDrawnWithNewLines);
    RUN_TEST(aControllerWithoutAScreenOfItsOwnGoesOnTheGames);
    RUN_TEST(anotherChoiceIsNoticed);
    RUN_TEST(onlyTheButtonsWithAPictureAreReplaced);
    RUN_TEST(theTriggersDoNotShowInEachOthersPlace);
    RUN_TEST(buttonsAreFoundWithTheirShape);
    RUN_TEST(aFaceButtonIsFoundFromAnother);
    RUN_TEST(marksMoveToTheSameButton);
    std::filesystem::remove_all(kFolder);
    return simple_test::finish();
}
