#include "title_picture.h"

#include "simple_test.h"

#include <SDL3/SDL.h>
#include <chrono>
#include <filesystem>
#include <string>
#include <thread>

using namespace title_picture;

namespace {

constexpr const char* kFileName = "titlescreen.png";
const std::filesystem::path kFolder =
    std::filesystem::temp_directory_path() / "retricky_title_picture_test";

// A picture of one colour, with the right half see-through by alpha.
void writePicture(const std::string& folder, int width, int height, Uint8 red, Uint8 alpha) {
    std::filesystem::create_directories(kFolder / folder);
    SDL_Surface* picture = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
    SDL_FillSurfaceRect(picture, nullptr, SDL_MapSurfaceRGBA(picture, red, 0, 0, 255));
    const SDL_Rect right{width / 2, 0, width - width / 2, height};
    SDL_FillSurfaceRect(picture, &right, SDL_MapSurfaceRGBA(picture, red, 0, 0, alpha));
    SDL_SavePNG(picture, (kFolder / folder / kFileName).string().c_str());
    SDL_DestroySurface(picture);
}

// Waits for the picture to be read.
std::optional<Halves> waitForCurrent() {
    std::optional<Halves> picture = current();
    for (int tries = 0; tries < 200 && !picture; ++tries) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        picture = current();
    }
    return picture;
}

} // namespace

void aPictureIsCutDownTheMiddle() {
    writePicture("cut", 64, 20, 200, 128);
    const std::optional<Halves> halves = read(kFolder / "cut" / kFileName);
    CHECK(halves.has_value());
    CHECK_EQUAL(halves->left->width, 32u);
    CHECK_EQUAL(halves->right->width, 32u);
    CHECK_EQUAL(halves->right->height, 20u);
    CHECK_EQUAL(halves->left->pixels.front(), 0xFF0000C8u);
}

void coloursAreMultipliedByAlpha() {
    const std::optional<Halves> halves = read(kFolder / "cut" / kFileName);
    CHECK(halves.has_value());
    CHECK_EQUAL(halves->right->pixels.front(), 0x80000064u); // 200 x 128 / 255.
}

void itHasSmallerLevels() {
    const std::optional<Halves> halves = read(kFolder / "cut" / kFileName);
    CHECK(halves.has_value());
    CHECK_EQUAL(halves->left->levels, 4u);
    CHECK_EQUAL(halves->left->smallerLevels.size(), std::size_t{3});
    CHECK_EQUAL(halves->left->smallerLevels[0].size(), std::size_t{16 * 10});
    CHECK_EQUAL(halves->left->smallerLevels[2].back(), 0xFF0000C8u);
}

void aMissingFileIsNotAPicture() {
    CHECK(!read(kFolder / "nowhere" / kFileName));
}

// 208 lines are 520 of the 640 units, so the whole is 256 lines high.
void anOrdinaryPictureKeepsItsShape() {
    writePicture("wide", 370, 208, 200, 255);
    const std::optional<Halves> halves = read(kFolder / "wide" / kFileName);
    CHECK(halves.has_value());
    CHECK_EQUAL(halves->left->width, 407u);
    CHECK_EQUAL(halves->left->height, 256u);
    const auto pixel = [&halves](std::size_t x, std::size_t y) {
        return halves->left->pixels[y * halves->left->width + x];
    };
    CHECK_EQUAL(pixel(406, 128), 0xFF0000C8u);
    CHECK_EQUAL(pixel(225, 128), 0xFF0000C8u); // 222 is the first column of the picture,
    CHECK_EQUAL(pixel(218, 128), 0xFF000000u); // with black beside it
    CHECK_EQUAL(pixel(300, 20), 0xFF000000u);  // and above it.
}

void nothingIsPutAroundASeeThroughEdge() {
    writePicture("logo", 370, 208, 200, 0);
    const std::optional<Halves> halves = read(kFolder / "logo" / kFileName);
    CHECK(halves.has_value());
    CHECK_EQUAL(halves->right->pixels.back(), 0u);
}

void thePictureInTheFolderIsShown() {
    writePicture("mods/ui/title", 64, 20, 20, 255);
    setUserData(kFolder / "user-data");
    const std::optional<Halves> picture = waitForCurrent();
    CHECK(picture.has_value());
    CHECK_EQUAL(picture->left->pixels.front(), 0xFF000014u);

    // Not while another choice has been made.
    setChoice("retricky");
    std::this_thread::sleep_for(std::chrono::milliseconds(1100)); // It looks once a second.
    CHECK(!title_picture::current());
}

int main() {
    std::filesystem::remove_all(kFolder);
    RUN_TEST(aPictureIsCutDownTheMiddle);
    RUN_TEST(coloursAreMultipliedByAlpha);
    RUN_TEST(itHasSmallerLevels);
    RUN_TEST(aMissingFileIsNotAPicture);
    RUN_TEST(anOrdinaryPictureKeepsItsShape);
    RUN_TEST(nothingIsPutAroundASeeThroughEdge);
    RUN_TEST(thePictureInTheFolderIsShown);
    std::filesystem::remove_all(kFolder);
    return simple_test::finish();
}
