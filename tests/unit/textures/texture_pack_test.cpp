// Checks reading and writing BC7 blocks, and finding and reading HD texture packs
// (textures/).

#include "retricky/textures/bc7.h"
#include "retricky/textures/texture_file.h"
#include "retricky/textures/texture_pack.h"

#include "simple_test.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <set>
#include <string>
#include <vector>

using namespace retricky::textures;

namespace {

std::uint32_t rgba(std::uint32_t r, std::uint32_t g, std::uint32_t b, std::uint32_t a) {
    return r | g << 8 | b << 16 | a << 24;
}

// The most a channel of any pixel differs.
int largestDifference(const std::vector<std::uint32_t>& a, const std::vector<std::uint32_t>& b) {
    int most = a.size() == b.size() ? 0 : 256;
    for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
        for (int shift = 0; shift < 32; shift += 8) {
            const auto channel = [shift](std::uint32_t pixel) {
                return static_cast<int>((pixel >> shift) & 0xFF);
            };
            most = std::max(most, std::abs(channel(a[i]) - channel(b[i])));
        }
    }
    return most;
}

CompressedTexture textureOf(const std::vector<std::uint32_t>& pixels, std::uint32_t side) {
    return {side, side, 1, encode(pixels, side, side)};
}

const std::filesystem::path testFolder =
    std::filesystem::temp_directory_path() / "retricky-texture-pack-test";

void encodedPicturesReadBackNearlyTheSame() {
    std::vector<std::uint32_t> pixels;
    for (std::uint32_t y = 0; y < 16; ++y) {
        for (std::uint32_t x = 0; x < 16; ++x) {
            pixels.push_back(rgba(x * 8, 40 + x * 4, 200 - x * 6, 255));
        }
    }
    CHECK(largestDifference(decode(encode(pixels, 16, 16), 16, 16), pixels) <= 4);
}

void solidAndSeeThroughStayExact() {
    for (const std::uint32_t alpha : {0u, 255u}) {
        const std::vector<std::uint32_t> pixels(16, rgba(alpha, alpha, alpha, alpha));
        CHECK(decode(encode(pixels, 4, 4), 4, 4) == pixels);
    }
}

// Blocks in the modes that ReTricky does not write itself, with every bit after the
// mode zero: solid black, or see-through where the mode has alpha.
void readsEveryMode() {
    for (int mode = 0; mode < 8; ++mode) {
        Block block{};
        block[0] = static_cast<std::uint8_t>(1 << mode);
        const BlockPixels pixels = decodeBlock(block);
        CHECK_EQUAL(pixels[5], rgba(0, 0, 0, mode < 4 ? 255 : 0));
    }
}

void theSceneIsTwiceAsBright() {
    const std::vector<std::uint32_t> pixels(64, rgba(100, 60, 20, 128));
    const CompressedTexture result = prepare({8, 8, pixels}, Ps2Texture{});
    CHECK_EQUAL(result.levels, 2u); // 8 and 4 pixels.
    CHECK_EQUAL(result.blocks.size(), compressedSize(8, 8) + compressedSize(4, 4));
    const std::vector<std::uint32_t> wanted(64, rgba(200, 120, 40, 255));
    CHECK(largestDifference(decode(result.blocks, 8, 8), wanted) <= 1);
}

void menusAreALittleBrighter() {
    const std::vector<std::uint32_t> pixels(16, rgba(100, 60, 203, 64));
    Ps2Texture texture;
    texture.look = Look::kMenu;
    const std::vector<std::uint32_t> wanted(16, rgba(126, 75, 255, 128));
    const CompressedTexture result = prepare({4, 4, pixels}, texture);
    CHECK(largestDifference(decode(result.blocks, 4, 4), wanted) <= 1);
}

void picturesWithTheXboxsNameStayAsTheyAre() {
    const std::vector<std::uint32_t> pixels(64, rgba(100, 60, 20, 128));
    const CompressedTexture result = prepare({8, 8, pixels}, std::nullopt);
    CHECK_EQUAL(result.levels, 2u);
    CHECK(largestDifference(decode(result.blocks, 8, 8), pixels) <= 1);
}

void cutoutsGetTheColoursBesideThem() {
    // Green on the left; see-through black on the right.
    std::vector<std::uint32_t> pixels;
    for (std::uint32_t i = 0; i < 64; ++i) {
        pixels.push_back(i % 8 < 4 ? rgba(10, 100, 10, 128) : 0);
    }
    Ps2Texture texture;
    const auto topRight = [&] { return decode(prepare({8, 8, pixels}, texture).blocks, 8, 8)[7]; };
    CHECK(topRight() == 0);
    texture.cutout = true;
    CHECK(topRight() >> 24 == 0);
    CHECK((topRight() >> 8 & 0xFF) > 190);
}

void damagedFilesAreRefused() {
    const std::filesystem::path file = testFolder / "damaged.dds";
    const CompressedTexture texture = textureOf(std::vector<std::uint32_t>(64, 0xFF336699), 8);
    CHECK(writeTextureFile(texture, file));
    const auto read = readTextureFile(file);
    CHECK(read && read->width == 8 && read->blocks == texture.blocks);

    std::filesystem::resize_file(file, std::filesystem::file_size(file) - 1);
    CHECK(!readTextureFile(file));
    std::filesystem::resize_file(file, 40);
    CHECK(!readTextureFile(file));
    CHECK(!readTextureFile(testFolder / "missing.dds"));

    // A width that would take all the memory there is.
    CHECK(writeTextureFile(texture, file));
    std::fstream bytes(file, std::ios::in | std::ios::out | std::ios::binary);
    bytes.seekp(16);
    bytes.write("\xFF\xFF\xFF\x7F", 4);
    bytes.close();
    CHECK(!readTextureFile(file));
}

void readsAList() {
    const std::vector<Ps2Texture> list = readPs2List("# A note\n"
                                                     "\n"
                                                     "abc-1 00000000000000ff scene cutout\r\n"
                                                     "abc-2 123456789abcdef0 menu\n"
                                                     "abc-3 12 menu\n");
    CHECK_EQUAL(list.size(), std::size_t{2});
    CHECK_EQUAL(list[0].name, std::string("abc-1"));
    CHECK_EQUAL(list[0].contentHash, std::uint64_t{255});
    CHECK(list[0].look == Look::kScene && list[0].cutout);
    CHECK(list[1].look == Look::kMenu && !list[1].cutout);
}

void theListThatComesWithReTrickyIsWhole() {
    std::set<std::uint64_t> hashes;
    for (const Ps2Texture& texture : ps2List()) {
        CHECK(hashes.insert(texture.contentHash).second);
        CHECK_EQUAL(hashInFileName(hashText(texture.contentHash) + ".dds"), texture.contentHash);
    }
    CHECK_EQUAL(hashes.size(), std::size_t{1863});
}

void addFile(const std::filesystem::path& file) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file) << "a picture";
}

void onlyFoldersWithUsablePicturesArePacks() {
    const std::filesystem::path packs = testFolder / "texturepacks";
    CHECK(packsIn(packs).empty()); // Not there yet.

    addFile(packs / "Yours" / "0123456789abcdef.png");
    addFile(packs / "Bl4ckH4nd" / "SLUS-20326" / "replacements" / (ps2List()[0].name + ".DDS"));
    addFile(packs / "Holiday photos" / "beach.png");
    addFile(packs / "0123456789abcdef.png"); // In no folder of its own.
    std::filesystem::create_directories(packs / "Empty");
    CHECK(packsIn(packs) == std::vector<std::string>({"Bl4ckH4nd", "Yours"}));
}

void aPackIsKnownByTheTexturesItCovers() {
    const std::filesystem::path folder = testFolder / "names";
    addFile(folder / "ps2-a.dds");
    addFile(folder / "deeper" / "ps2-b.png");
    addFile(folder / "0000000000000003.png");
    addFile(folder / "ps2-c.dds");
    addFile(folder / "readme.txt");
    const Pack pack = readPack(folder, readPs2List("ps2-a 0000000000000001 scene\n"
                                                   "ps2-a 0000000000000002 menu\n"
                                                   "ps2-b 0000000000000004 scene\n"
                                                   "ps2-c 0000000000000003 scene\n"
                                                   "ps2-d 0000000000000005 scene\n"));
    CHECK_EQUAL(pack.size(), std::size_t{4});
    CHECK(pack.at(1).file == pack.at(2).file);
    CHECK(pack.at(2).ps2 && pack.at(2).ps2->look == Look::kMenu);
    CHECK(pack.at(4).file.filename() == "ps2-b.png");

    // The Xbox's name wins over the PS2's.
    CHECK(!pack.at(3).ps2);
    CHECK(pack.at(3).file.filename() == "0000000000000003.png");
}

void picturesAreKeptUntilTheyChange() {
    const std::filesystem::path file = testFolder / "kept" / "ps2.png";
    const std::filesystem::path cache = testFolder / "cache" / "kept";
    addFile(file);
    int timesRead = 0;
    std::uint32_t colour = rgba(50, 50, 50, 128);
    const auto readPng = [&](const std::filesystem::path&) -> std::optional<Picture> {
        ++timesRead;
        return Picture{8, 8, std::vector<std::uint32_t>(64, colour)};
    };
    const auto firstPixel = [&] {
        const auto texture = readPicture({file, Ps2Texture{}}, 7, cache, readPng);
        CHECK(texture && texture->levels == 2);
        return texture ? decode(texture->blocks, 8, 8)[0] & 0xFF : 0;
    };

    CHECK_EQUAL(firstPixel(), 100u);
    CHECK_EQUAL(firstPixel(), 100u);
    CHECK_EQUAL(timesRead, 1);

    colour = rgba(80, 80, 80, 128);
    const auto saved = std::filesystem::last_write_time(file);
    std::filesystem::last_write_time(file, saved + std::chrono::minutes(1));
    CHECK_EQUAL(firstPixel(), 160u);
    CHECK_EQUAL(timesRead, 2);
}

void picturesThatCannotBeUsedAreRefused() {
    const std::filesystem::path cache = testFolder / "cache" / "refused";
    const std::filesystem::path damaged = testFolder / "refused" / "damaged.dds";
    addFile(damaged);
    const PngReader oddSize = [](const std::filesystem::path&) {
        return Picture{6, 8, std::vector<std::uint32_t>(48)};
    };
    CHECK(!readPicture({damaged, Ps2Texture{}}, 1, cache, oddSize));
    CHECK(!readPicture({damaged, std::nullopt}, 1, cache, oddSize));

    const std::filesystem::path odd = testFolder / "refused" / "odd.png";
    addFile(odd);
    CHECK(!readPicture({odd, std::nullopt}, 2, cache, oddSize));
    CHECK(!readPicture({testFolder / "missing.png", std::nullopt}, 3, cache, oddSize));
    CHECK(!std::filesystem::exists(cache));
}

} // namespace

int main() {
    std::filesystem::remove_all(testFolder);
    std::filesystem::create_directories(testFolder);
    RUN_TEST(encodedPicturesReadBackNearlyTheSame);
    RUN_TEST(solidAndSeeThroughStayExact);
    RUN_TEST(readsEveryMode);
    RUN_TEST(theSceneIsTwiceAsBright);
    RUN_TEST(menusAreALittleBrighter);
    RUN_TEST(picturesWithTheXboxsNameStayAsTheyAre);
    RUN_TEST(cutoutsGetTheColoursBesideThem);
    RUN_TEST(damagedFilesAreRefused);
    RUN_TEST(readsAList);
    RUN_TEST(theListThatComesWithReTrickyIsWhole);
    RUN_TEST(onlyFoldersWithUsablePicturesArePacks);
    RUN_TEST(aPackIsKnownByTheTexturesItCovers);
    RUN_TEST(picturesAreKeptUntilTheyChange);
    RUN_TEST(picturesThatCannotBeUsedAreRefused);
    std::filesystem::remove_all(testFolder);
    return simple_test::finish();
}
