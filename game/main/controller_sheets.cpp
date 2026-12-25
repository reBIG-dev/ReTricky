// See controller_sheets.h.

#include "controller_sheets.h"

#include "game_pictures.h"
#include "texture_decoder.h"

#include "retricky/core/log.h"

#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>

namespace controller_sheets {

namespace {

using controller_pictures::Sheet;
using game_window::TextureImage;
using ImagePointer = std::shared_ptr<const TextureImage>;
using Clock = std::chrono::steady_clock;

// The Basic Controls screen, from the start of the game until it is first
// shown, and the choice of controller it was drawn for.
ImagePointer firstScreen;
std::uint32_t firstScreenChoice = 0;

// The other sheets drawn so far, and the choice of controller they were drawn for.
std::map<Sheet, ImagePointer> drawnSheets;
std::uint32_t drawnSheetsChoice = 0;

// A sheet to draw, so many times the size of the game's.
std::shared_ptr<TextureImage> emptySheet(const TextureImage& original, std::uint32_t times,
                                         std::uint32_t levels) {
    auto image = std::make_shared<TextureImage>();
    image->width = original.width * times;
    image->height = original.height * times;
    image->levels = levels;
    image->redrawn = true;
    return image;
}

ImagePointer drawSmall(Sheet sheet, const ImagePointer& original) {
    using controller_pictures::kQuickEnlarged;
    const auto image = emptySheet(*original, kQuickEnlarged, controller_pictures::kQuickLevels);
    original->waitUntilDecoded();
    image->pixels = original->pixels;
    controller_pictures::redraw(sheet, *image, kQuickEnlarged);
    return image;
}

std::string millisecondsSince(Clock::time_point start) {
    return std::to_string(
               std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start)
                   .count()) +
           " ms";
}

ImagePointer startDrawing(Sheet sheet, const ImagePointer& original) {
    using controller_pictures::kEnlarged;
    const Clock::time_point smallStart = Clock::now();
    const auto image = emptySheet(*original, kEnlarged, controller_pictures::kLevels);
    image->meanwhile = drawSmall(sheet, original);
    retricky::core::logInfo("controllers", "Drew a small sheet for the chosen controller in " +
                                               millisecondsSince(smallStart));
    image->decoded = texture_decoder::runLater([sheet, original, image] {
        const Clock::time_point start = Clock::now();
        image->pixels = original->pixels;
        controller_pictures::redraw(sheet, *image, kEnlarged);
        retricky::core::logInfo("controllers", "Drew a sheet for the chosen controller in " +
                                                   millisecondsSince(start));
    });
    return image;
}

} // namespace

void prepareFirstScreen(const std::filesystem::path& gameData) {
    if (!controller_pictures::isRedrawn(Sheet::kBasicControls)) {
        return;
    }
    game_pictures::Reader reader(gameData);
    std::optional<game_pictures::Picture> picture =
        reader.read({"menus/basic-controls", "data/textures/splash.xsh", "", "cont"});
    if (!picture ||
        controller_pictures::sheetWithHash(picture->contentHash) != Sheet::kBasicControls) {
        return; // Drawn once the game shows it.
    }
    firstScreenChoice = controller_pictures::choice();
    firstScreen = startDrawing(Sheet::kBasicControls,
                               std::make_shared<TextureImage>(std::move(picture->image)));
}

ImagePointer redrawn(Sheet sheet, const ImagePointer& original) {
    if (sheet == Sheet::kBasicControls && firstScreen) {
        const ImagePointer prepared = std::exchange(firstScreen, nullptr);
        if (firstScreenChoice == controller_pictures::choice()) {
            return prepared;
        }
    }
    if (drawnSheetsChoice != controller_pictures::choice()) {
        drawnSheets.clear();
        drawnSheetsChoice = controller_pictures::choice();
    }
    ImagePointer& drawn = drawnSheets[sheet];
    if (!drawn) {
        drawn = startDrawing(sheet, original);
    }
    return drawn;
}

} // namespace controller_sheets
