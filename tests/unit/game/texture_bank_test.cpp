#include "texture_bank.h"

#include "simple_test.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using texture_bank::readPicture;

namespace {

const std::filesystem::path kFile =
    std::filesystem::temp_directory_path() / "retricky_texture_bank_test.xsh";

struct TestPicture {
    std::uint8_t format;
    std::uint32_t width;
    std::uint32_t height;
    std::string pixels;
};

void addNumber(std::string& bytes, std::size_t number, int size) {
    for (int i = 0; i < size; ++i) {
        bytes += static_cast<char>(number >> (8 * i) & 0xFF);
    }
}

std::string makeBank(const std::vector<TestPicture>& pictures) {
    std::string bank = "SHPX";
    addNumber(bank, 0, 4);
    addNumber(bank, pictures.size(), 4);
    bank += "G295";
    std::size_t place = 16 + 8 * pictures.size();
    for (const TestPicture& picture : pictures) {
        bank += "name";
        addNumber(bank, place, 4);
        place += 16 + picture.pixels.size();
    }

    for (const TestPicture& picture : pictures) {
        addNumber(bank, picture.format, 4);
        addNumber(bank, picture.width, 2);
        addNumber(bank, picture.height, 2);
        addNumber(bank, 0, 8);
        bank += picture.pixels;
    }
    return bank;
}

void save(const std::string& bank) {
    std::ofstream(kFile, std::ios::binary) << bank;
}

// Blue, green, red and alpha.
const TestPicture kFourPixels = {0x7D, 2, 2,
                                 std::string("\x01\x02\x03\x04\x05\x06\x07\x08"
                                             "\x09\x0A\x0B\x0C\x0D\x0E\x0F\x10",
                                             16)};
// A block of one colour, pure red.
const std::string kRedBlock("\x00\xF8\x00\xF8\x00\x00\x00\x00", 8);

void reads32Bits() {
    save(makeBank({{0x60, 4, 4, kRedBlock}, kFourPixels}));
    const auto image = readPicture(kFile, 1);
    CHECK(image != nullptr);
    if (!image) {
        return;
    }

    CHECK_EQUAL(image->width, 2u);
    CHECK_EQUAL(image->height, 2u);
    CHECK_EQUAL(image->levels, 2u);
    image->waitUntilDecoded();
    CHECK(image->pixels ==
          std::vector<std::uint32_t>({0x04010203, 0x08050607, 0x0C090A0B, 0x100D0E0F}));
    // The average of each: red 9, green 8, blue 7, alpha 10.
    CHECK_EQUAL(image->smallerLevels.size(), std::size_t{1});
    CHECK(image->smallerLevels.front() == std::vector<std::uint32_t>({0x0A070809}));
}

void readsPartsOfBlocks() {
    // 6 x 2 pixels take two blocks of 4 x 4.
    save(makeBank({{0x60, 6, 2, kRedBlock + kRedBlock}}));
    const auto image = readPicture(kFile, 0);
    CHECK(image != nullptr);
    if (!image) {
        return;
    }

    image->waitUntilDecoded();
    CHECK(image->pixels == std::vector<std::uint32_t>(12, 0xFF0000FF));
    CHECK_EQUAL(image->levels, 3u);
    CHECK_EQUAL(image->smallerLevels.size(), std::size_t{2});
    CHECK_EQUAL(image->smallerLevels[0].size(), std::size_t{3});
    CHECK_EQUAL(image->smallerLevels[1].size(), std::size_t{1});
}

void refusesWhatIsNoPicture() {
    CHECK(readPicture(kFile.string() + ".missing", 0) == nullptr);
    const std::string bank = makeBank({kFourPixels});
    save(bank);
    CHECK(readPicture(kFile, 0) != nullptr);
    CHECK(readPicture(kFile, 1) == nullptr);
    CHECK(readPicture(kFile, -1) == nullptr);

    save(makeBank({{0x42, 2, 2, kFourPixels.pixels}}));
    CHECK(readPicture(kFile, 0) == nullptr);
    save(makeBank({{0x7D, 0, 2, kFourPixels.pixels}}));
    CHECK(readPicture(kFile, 0) == nullptr);

    // Cut off anywhere.
    for (std::size_t size = 0; size < bank.size(); ++size) {
        save(bank.substr(0, size));
        CHECK(readPicture(kFile, 0) == nullptr);
    }
}

} // namespace

int main() {
    RUN_TEST(reads32Bits);
    RUN_TEST(readsPartsOfBlocks);
    RUN_TEST(refusesWhatIsNoPicture);
    std::filesystem::remove(kFile);
    return simple_test::finish();
}
