// Checks reading Xbox texture headers and decoding their mip levels
// (xbox_texture.h).

#include "xbox_texture.h"

#include "simple_test.h"

#include <cstdint>
#include <vector>

namespace {

// A format word for a swizzled power-of-two texture: colour format, log2 of
// the width and height, and the number of mip levels.
std::uint32_t formatWord(std::uint32_t colourFormat, std::uint32_t log2Width,
                         std::uint32_t log2Height, std::uint32_t levels) {
    return (colourFormat << 8) | (levels << 16) | (log2Width << 20) | (log2Height << 24);
}

constexpr std::uint32_t kA8R8G8B8 = 0x06;
constexpr std::uint32_t kDxt1 = 0x0C;
constexpr std::uint32_t kLinearA8R8G8B8 = 0x12;

void readsTheMipLevelCount() {
    xbox_texture::Description texture;
    CHECK(xbox_texture::describe(formatWord(kA8R8G8B8, 3, 2, 4), 0, texture));
    CHECK(texture.width == 8);
    CHECK(texture.height == 4);
    CHECK(texture.levels == 4);
}

void levelsHalveDownToOnePixel() {
    xbox_texture::Description texture;
    CHECK(xbox_texture::describe(formatWord(kA8R8G8B8, 3, 2, 4), 0, texture));
    // 8 x 4, 4 x 2, 2 x 1, 1 x 1, four bytes a pixel, one after another.
    CHECK(texture.levelWidth(2) == 2);
    CHECK(texture.levelHeight(2) == 1);
    CHECK(texture.levelHeight(3) == 1);
    CHECK(texture.levelStart(0) == 0);
    CHECK(texture.levelStart(1) == 128);
    CHECK(texture.levelStart(2) == 160);
    CHECK(texture.levelStart(3) == 168);
    CHECK(texture.allLevelsSize() == 172);
}

void noMoreLevelsThanTheSizeAllows() {
    xbox_texture::Description texture;
    CHECK(xbox_texture::describe(formatWord(kA8R8G8B8, 2, 2, 15), 0, texture));
    CHECK(texture.levels == 3); // 4 x 4, 2 x 2, 1 x 1.
    CHECK(xbox_texture::describe(formatWord(kA8R8G8B8, 2, 2, 0), 0, texture));
    CHECK(texture.levels == 1);
}

void compressedLevelsTakeWholeBlocks() {
    xbox_texture::Description texture;
    CHECK(xbox_texture::describe(formatWord(kDxt1, 3, 3, 4), 0, texture));
    // 8 x 8 is four blocks; 4 x 4, 2 x 2 and 1 x 1 are one block each.
    CHECK(texture.levelSize(0) == 32);
    CHECK(texture.levelSize(1) == 8);
    CHECK(texture.levelSize(3) == 8);
    CHECK(texture.allLevelsSize() == 56);
}

void linearTexturesHaveOneLevel() {
    xbox_texture::Description texture;
    const std::uint32_t size = (10 - 1) | ((6 - 1) << 12) | (0u << 24); // 10 x 6, pitch 64.
    CHECK(xbox_texture::describe(formatWord(kLinearA8R8G8B8, 0, 0, 5), size, texture));
    CHECK(texture.levels == 1);
    CHECK(texture.allLevelsSize() == texture.dataSize());
}

void decodesEachLevelFromItsOwnPlace() {
    xbox_texture::Description texture;
    CHECK(xbox_texture::describe(formatWord(kA8R8G8B8, 1, 1, 2), 0, texture));

    // Level 0 is 2 x 2 of one colour, level 1 is 1 x 1 of another.
    std::vector<std::uint8_t> data;
    auto addPixel = [&](std::uint32_t argb) {
        for (int byte = 0; byte < 4; ++byte) {
            data.push_back(static_cast<std::uint8_t>(argb >> (8 * byte)));
        }
    };

    for (int i = 0; i < 4; ++i) {
        addPixel(0xFF102030);
    }

    addPixel(0x80405060);
    const std::vector<std::uint32_t> top = xbox_texture::decodeLevel(texture, data, 0);
    const std::vector<std::uint32_t> smaller = xbox_texture::decodeLevel(texture, data, 1);
    CHECK(top.size() == 4);
    CHECK(top[3] == 0xFF302010); // Bytes R, G, B, A.
    CHECK(smaller.size() == 1);
    CHECK(smaller[0] == 0x80605040);
}

} // namespace

int main() {
    RUN_TEST(readsTheMipLevelCount);
    RUN_TEST(levelsHalveDownToOnePixel);
    RUN_TEST(noMoreLevelsThanTheSizeAllows);
    RUN_TEST(compressedLevelsTakeWholeBlocks);
    RUN_TEST(linearTexturesHaveOneLevel);
    RUN_TEST(decodesEachLevelFromItsOwnPlace);
    return simple_test::finish();
}
