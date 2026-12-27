#include "own_pictures.h"

#include "game_pictures.h"
#include "simple_test.h"

#include <SDL3/SDL.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <vector>

using game_window::TextureImage;

namespace {

const std::filesystem::path kFolder =
    std::filesystem::temp_directory_path() / "retricky_own_pictures_test";
const std::filesystem::path kGameData = kFolder / "game-data";
const std::filesystem::path kPictures = kFolder / "pictures";
const std::filesystem::path kLetters = kFolder / "mods/ui/letters/ReTricky";

void add(std::vector<std::uint8_t>& bytes, std::uint32_t value, int size) {
    for (int i = 0; i < size; ++i) {
        bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    }
}

// A game file with one picture, rpb1 of 4 x 4 pixels, all of them solid red.
void writeGameFile() {
    std::vector<std::uint8_t> bytes = {'S', 'H', 'P', 'X'};
    add(bytes, 0, 4); // The size, which nothing reads.
    add(bytes, 1, 4);

    for (const char letter : std::string("G278rpb1")) {
        bytes.push_back(static_cast<std::uint8_t>(letter));
    }

    add(bytes, 24, 4);   // Where the picture is.
    add(bytes, 0x7D, 4); // Blue, green, red, alpha.
    add(bytes, 4, 2);
    add(bytes, 4, 2);
    add(bytes, 0, 4);
    add(bytes, 0, 4);

    for (int i = 0; i < 16; ++i) {
        add(bytes, 0xFFFF0000u, 4);
    }

    std::filesystem::create_directories(kGameData / "data/textures");
    std::ofstream file(kGameData / "data/textures/rp_mac.xsh", std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
}

// A game file with the large letters: none in its list, and a picture of 4 x 4 pixels.
void writeFontFile() {
    std::vector<std::uint8_t> bytes = {'F', 'N', 'T', 'F'};
    add(bytes, 0, 24);
    add(bytes, 32, 4);   // Where the picture is.
    add(bytes, 0x7A, 4); // Four bits a pixel.
    add(bytes, 4, 2);
    add(bytes, 4, 2);
    add(bytes, 0, 8);
    add(bytes, 0xFFFFFFFFu, 4);
    add(bytes, 0xFFFFFFFFu, 4);

    std::filesystem::create_directories(kGameData / "data/fonts");
    std::ofstream file(kGameData / "data/fonts/title.ffn", std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
}

// A picture with a left half of one colour and a wholly see-through right half.
void writePicture(const std::filesystem::path& file, int size, Uint8 green) {
    std::filesystem::create_directories(file.parent_path());
    SDL_Surface* picture = SDL_CreateSurface(size, size, SDL_PIXELFORMAT_RGBA32);
    SDL_FillSurfaceRect(picture, nullptr, SDL_MapSurfaceRGBA(picture, 0, 0, 0, 0));
    const SDL_Rect left{0, 0, size / 2, size};
    SDL_FillSurfaceRect(picture, &left, SDL_MapSurfaceRGBA(picture, 0, green, 0, 255));
    SDL_SavePNG(picture, file.string().c_str());
    SDL_DestroySurface(picture);
}

std::optional<game_pictures::Picture> readPicture(const std::string& name) {
    game_pictures::Reader reader(kGameData);
    for (const game_pictures::Source& source : game_pictures::all()) {
        if (source.name == name) {
            return reader.read(source);
        }
    }
    return std::nullopt;
}

std::optional<game_pictures::Picture> readMac() {
    return readPicture("rider-profiles/mac-1");
}

// Asks for the replacement until it is as wanted, for a few seconds at most.
template <typename Wanted>
std::shared_ptr<const TextureImage> waitFor(std::uint64_t hash, Wanted wanted) {
    std::shared_ptr<const TextureImage> picture = own_pictures::replacementFor(hash);
    for (int tries = 0; tries < 500 && !wanted(picture); ++tries) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        picture = own_pictures::replacementFor(hash);
    }
    return picture;
}

} // namespace

void everyPictureHasANameOfItsOwn() {
    std::set<std::string> names;
    for (const game_pictures::Source& source : game_pictures::all()) {
        CHECK(names.insert(source.name).second);
    }
    CHECK_EQUAL(names.size(), std::size_t{484});
}

void aGamePictureIsRead() {
    const auto mac = readMac();
    CHECK(mac.has_value());
    CHECK_EQUAL(mac->image.width, 4u);
    CHECK_EQUAL(mac->image.pixels.size(), std::size_t{16});
    CHECK_EQUAL(mac->image.pixels.front(), 0xFF0000FFu);
}

void smallerLevelsStopAtTheGamesSize() {
    writePicture(kFolder / "levels.png", 32, 200);
    const auto image = own_pictures::read(kFolder / "levels.png", 8);
    CHECK(image.has_value());
    CHECK_EQUAL(image->levels, 3u); // 32, 16 and 8.
    CHECK_EQUAL(image->smallerLevels.size(), std::size_t{2});
    CHECK_EQUAL(image->smallerLevels[1].size(), std::size_t{64});
    CHECK_EQUAL(image->smallerLevels[1].front(), 0xFF00C800u);
}

void seeThroughPixelsTakeTheColourBesideThem() {
    // 6 x 6, so that the edge of the shape is inside a pixel of the next level.
    writePicture(kFolder / "rim.png", 6, 200);
    const auto image = own_pictures::read(kFolder / "rim.png", 2);
    CHECK(image.has_value());
    CHECK_EQUAL(image->pixels[2], 0xFF00C800u);
    CHECK_EQUAL(image->pixels[3], 0x0000C800u);
}

void onlyTheOriginalsNotThereAreSaved() {
    // The test's game files hold one picture, so the others fail.
    CHECK(!own_pictures::saveOriginals(kGameData, kPictures));
    const std::filesystem::path saved = kPictures / "originals/rider-profiles/mac-1.png";
    CHECK(std::filesystem::exists(saved));
    writePicture(saved, 8, 100);
    own_pictures::saveOriginals(kGameData, kPictures);
    const auto image = own_pictures::read(saved, 8);
    CHECK(image.has_value());
    CHECK_EQUAL(image->width, 8u);
}

void aFileReplacesThePictureWithItsName() {
    const std::uint64_t hash = readMac()->contentHash;
    own_pictures::setFolders(kGameData, kPictures, kLetters);
    own_pictures::setShown(true, true);
    const std::filesystem::path file = kPictures / "rider-profiles/mac-1.png";

    // The originals do not replace anything.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    CHECK(own_pictures::replacementFor(hash) == nullptr);

    writePicture(file, 16, 200);
    const auto first = waitFor(hash, [](const auto& picture) { return picture != nullptr; });
    CHECK(first != nullptr);
    CHECK_EQUAL(first->width, 16u);
    CHECK(own_pictures::replacementFor(hash + 1) == nullptr);

    // Saved again while the game runs.
    writePicture(file, 32, 200);
    const auto second = waitFor(
        hash, [](const auto& picture) { return picture != nullptr && picture->width == 32; });
    CHECK_EQUAL(second->width, 32u);

    // Letters and other pictures are switched on and off by themselves.
    own_pictures::setShown(false, true);
    CHECK(own_pictures::replacementFor(hash) == nullptr);
    own_pictures::setShown(true, false);
    CHECK(own_pictures::replacementFor(hash) != nullptr);

    std::filesystem::remove(file);
    CHECK(waitFor(hash, [](const auto& picture) { return picture == nullptr; }) == nullptr);
}

// Uses the folders set by the test before.
void thePlayersLettersComeBeforeReTrickys() {
    const std::uint64_t hash = readPicture("letters/large")->contentHash;
    const std::filesystem::path players = kPictures / "letters/large.png";
    const auto waitForWidth = [hash](std::uint32_t width) {
        const auto picture = waitFor(
            hash, [width](const auto& shown) { return shown != nullptr && shown->width == width; });
        return picture != nullptr && picture->width == width;
    };

    own_pictures::setShown(false, true);
    writePicture(kLetters / "large.png", 16, 200);
    CHECK(waitForWidth(16));
    writePicture(players, 32, 200);
    CHECK(waitForWidth(32));

    // Without the player's, ReTricky's are back.
    std::filesystem::remove(players);
    CHECK(waitForWidth(16));
}

int main() {
    std::filesystem::remove_all(kFolder);
    writeGameFile();
    writeFontFile();
    RUN_TEST(everyPictureHasANameOfItsOwn);
    RUN_TEST(aGamePictureIsRead);
    RUN_TEST(smallerLevelsStopAtTheGamesSize);
    RUN_TEST(seeThroughPixelsTakeTheColourBesideThem);
    RUN_TEST(onlyTheOriginalsNotThereAreSaved);
    RUN_TEST(aFileReplacesThePictureWithItsName);
    RUN_TEST(thePlayersLettersComeBeforeReTrickys);
    std::filesystem::remove_all(kFolder);
    return simple_test::finish();
}
