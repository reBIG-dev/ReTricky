// Checks reading and writing BC7 blocks, and importing an HD texture pack
// (textures/).

#include "retricky/textures/bc7.h"
#include "retricky/textures/texture_file.h"
#include "retricky/textures/texture_pack.h"

#include "simple_test.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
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
    PackEntry entry;
    const CompressedTexture result = convertTexture(textureOf(pixels, 8), entry);
    CHECK_EQUAL(result.levels, 2u); // 8 and 4 pixels.
    CHECK_EQUAL(result.blocks.size(), compressedSize(8, 8) + compressedSize(4, 4));
    const std::vector<std::uint32_t> wanted(64, rgba(200, 120, 40, 255));
    CHECK(largestDifference(decode(result.blocks, 8, 8), wanted) <= 1);
}

void menusAreALittleBrighter() {
    const std::vector<std::uint32_t> pixels(16, rgba(100, 60, 203, 64));
    PackEntry entry;
    entry.look = Look::kMenu;
    const std::vector<std::uint32_t> wanted(16, rgba(126, 75, 255, 128));
    const CompressedTexture result = convertTexture(textureOf(pixels, 4), entry);
    CHECK(largestDifference(decode(result.blocks, 4, 4), wanted) <= 1);
}

void cutoutsGetTheColoursBesideThem() {
    // Green on the left; see-through black on the right.
    std::vector<std::uint32_t> pixels;
    for (std::uint32_t i = 0; i < 64; ++i) {
        pixels.push_back(i % 8 < 4 ? rgba(10, 100, 10, 128) : 0);
    }
    PackEntry entry;
    const auto topRight = [&] {
        return decode(convertTexture(textureOf(pixels, 8), entry).blocks, 8, 8)[7];
    };
    CHECK(topRight() == 0);
    entry.cutout = true;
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
    const std::vector<PackEntry> list = readPackList("# A note\n"
                                                     "\n"
                                                     "abc-1 00000000000000ff scene cutout\r\n"
                                                     "abc-2 123456789abcdef0 menu\n"
                                                     "abc-3 12 menu\n");
    CHECK_EQUAL(list.size(), std::size_t{2});
    CHECK_EQUAL(list[0].file, std::string("abc-1"));
    CHECK_EQUAL(list[0].contentHash, std::uint64_t{255});
    CHECK(list[0].look == Look::kScene && list[0].cutout);
    CHECK(list[1].look == Look::kMenu && !list[1].cutout);
}

void theListThatComesWithReTrickyIsWhole() {
    std::set<std::uint64_t> hashes;
    for (const PackEntry& entry : bl4ckh4ndList()) {
        CHECK(hashes.insert(entry.contentHash).second);
        CHECK_EQUAL(hashInFileName(importedFileName(entry.contentHash)), entry.contentHash);
    }
    CHECK_EQUAL(hashes.size(), std::size_t{1863});
}

void importsWhatIsThere() {
    const std::filesystem::path pack = testFolder / "pack" / "replacements";
    const std::filesystem::path imported = testFolder / "imported";
    std::filesystem::create_directories(pack);
    writeTextureFile(textureOf(std::vector<std::uint32_t>(64, rgba(50, 50, 50, 128)), 8),
                     pack / "good.dds");
    std::ofstream(pack / "bad.dds") << "not a picture";
    const std::vector<PackEntry> list = readPackList("good 0000000000000001 scene\n"
                                                     "bad 0000000000000002 scene\n"
                                                     "missing 0000000000000003 scene\n");
    ImportProgress progress;
    const ImportResult result = importPack(list, testFolder / "pack", imported, progress);
    CHECK_EQUAL(result.problem, std::string());
    CHECK_EQUAL(result.imported, std::size_t{1});
    CHECK_EQUAL(result.missing, std::size_t{1});
    CHECK_EQUAL(result.unreadable, std::size_t{1});
    CHECK(readTextureFile(imported / "0000000000000001.dds").has_value());

    // The wrong folder: the earlier import stays.
    std::filesystem::create_directories(testFolder / "empty");
    ImportProgress again;
    CHECK(!importPack(list, testFolder / "empty", imported, again).problem.empty());
    CHECK(std::filesystem::exists(imported / "0000000000000001.dds"));
    CHECK(!std::filesystem::exists(testFolder / "imported.importing"));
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
    RUN_TEST(cutoutsGetTheColoursBesideThem);
    RUN_TEST(damagedFilesAreRefused);
    RUN_TEST(readsAList);
    RUN_TEST(theListThatComesWithReTrickyIsWhole);
    RUN_TEST(importsWhatIsThere);
    std::filesystem::remove_all(testFolder);
    return simple_test::finish();
}
