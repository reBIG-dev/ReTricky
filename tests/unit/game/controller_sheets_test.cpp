#include "controller_sheets.h"

#include "simple_test.h"

#include <SDL3/SDL.h>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>

using controller_pictures::kEnlarged;
using controller_pictures::kQuickEnlarged;
using controller_pictures::Sheet;
using game_window::TextureImage;

namespace {

const std::filesystem::path kFolder =
    std::filesystem::temp_directory_path() / "retricky_controller_sheets_test";

constexpr std::uint32_t kSheetSize = 256;
constexpr std::uint32_t kRed = 0xFF0000FF; // As stored: red first, alpha last.
constexpr std::uint32_t kGreen = 0xFF00FF00;

void writeGreenIcon(const char* name) {
    std::filesystem::create_directories(kFolder / "ps2");
    SDL_Surface* picture = SDL_CreateSurface(32, 32, SDL_PIXELFORMAT_RGBA32);
    SDL_FillSurfaceRect(picture, nullptr, SDL_MapSurfaceRGBA(picture, 0, 255, 0, 255));
    SDL_SavePNG(picture, (kFolder / "ps2" / name).string().c_str());
    SDL_DestroySurface(picture);
}

std::shared_ptr<const TextureImage> redSheet() {
    auto image = std::make_shared<TextureImage>();
    image->width = image->height = kSheetSize;
    image->pixels.assign(std::size_t{kSheetSize} * kSheetSize, kRed);
    return image;
}

} // namespace

// The chosen controller's buttons are there at once, on a smaller sheet.
void aSmallSheetIsThereMeanwhile() {
    const std::shared_ptr<const TextureImage> original = redSheet();
    const auto sheet = controller_sheets::redrawn(Sheet::kRace, original);
    CHECK_EQUAL(sheet->width, kSheetSize * kEnlarged);
    CHECK(sheet->redrawn);
    const std::shared_ptr<const TextureImage> small = sheet->meanwhile;
    CHECK(small->isDecoded());
    CHECK_EQUAL(small->width, kSheetSize * kQuickEnlarged);
    CHECK_EQUAL(small->smallerLevels.size(), std::size_t{small->levels - 1});
    CHECK_EQUAL(small->pixels[(std::size_t{241} * small->width + 66) * kQuickEnlarged],
                kGreen); // A.

    sheet->waitUntilDecoded();
    CHECK(sheet->isDecoded());
    CHECK_EQUAL(sheet->pixels.size(), std::size_t{sheet->width} * sheet->height);
    CHECK_EQUAL(sheet->pixels[(std::size_t{241} * sheet->width + 66) * kEnlarged], kGreen); // A.
    CHECK_EQUAL(sheet->pixels[(std::size_t{60} * sheet->width + 100) * kEnlarged], kRed);
    CHECK_EQUAL(original->pixels.size(), std::size_t{kSheetSize} * kSheetSize);
}

// The game loads its sheets anew for each race.
void aSheetIsDrawnOnceForAController() {
    const auto sheet = controller_sheets::redrawn(Sheet::kTips, redSheet());
    CHECK(controller_sheets::redrawn(Sheet::kTips, redSheet()) == sheet);
    controller_pictures::setProfile("ps2");
    CHECK(controller_sheets::redrawn(Sheet::kTips, redSheet()) != sheet);
}

void withoutTheGamesFilesTheFirstScreenIsDrawnLater() {
    controller_sheets::prepareFirstScreen(kFolder / "nothing here");
    const std::shared_ptr<const TextureImage> original = redSheet();
    const auto screen = controller_sheets::redrawn(Sheet::kBasicControls, original);
    CHECK(screen->meanwhile != nullptr);
    screen->waitUntilDecoded();
}

int main() {
    std::filesystem::remove_all(kFolder);
    writeGreenIcon("cross.png");
    controller_pictures::setFolders(kFolder, kFolder);
    controller_pictures::setProfile("ps2");
    RUN_TEST(aSmallSheetIsThereMeanwhile);
    RUN_TEST(aSheetIsDrawnOnceForAController);
    RUN_TEST(withoutTheGamesFilesTheFirstScreenIsDrawnLater);
    std::filesystem::remove_all(kFolder);
    return simple_test::finish();
}
