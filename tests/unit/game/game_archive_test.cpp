// Checks reading files out of a .big archive, packed and not packed, and that
// damaged ones are refused.

#include "game_archive.h"

#include "simple_test.h"

#include <cstdint>
#include <string>
#include <string_view>

using game_archive::Bytes;

namespace {

Bytes bytesOf(std::string_view text) {
    return Bytes(text.begin(), text.end());
}

// "abcabcabcabc!": three new bytes and nine repeated from three back, then
// one new byte and the end.
const Bytes kPacked = {0x10, 0xFB, 0, 0, 13, 0x03 | (6 << 2), 2, 'a', 'b', 'c', 0xFC | 1, '!'};

Bytes archiveOf(std::string_view name, const Bytes& file) {
    const auto start = static_cast<std::uint8_t>(6 + 6 + name.size() + 1);
    Bytes archive = {0xC0, 0xFB, 0, start, 0, 1, 0, 0, start, 0, 0};
    archive.push_back(static_cast<std::uint8_t>(file.size()));
    archive.insert(archive.end(), name.begin(), name.end());
    archive.push_back(0);
    archive.insert(archive.end(), file.begin(), file.end());
    return archive;
}

void unpacksRepeatedBytes() {
    const auto unpacked = game_archive::unpack(kPacked);
    CHECK(unpacked.has_value());
    CHECK(unpacked == bytesOf("abcabcabcabc!"));
}

void readsFilesByName() {
    CHECK(game_archive::readFile(archiveOf("a.txt", bytesOf("hello")), "a.txt") ==
          bytesOf("hello"));
    CHECK(game_archive::readFile(archiveOf("b.txt", kPacked), "b.txt") == bytesOf("abcabcabcabc!"));
    CHECK(!game_archive::readFile(archiveOf("a.txt", bytesOf("hello")), "other.txt"));
}

void refusesDamagedFiles() {
    // Cut short anywhere, nothing is read past the end and nothing comes out.
    const Bytes archive = archiveOf("b.txt", kPacked);
    for (std::size_t size = 0; size < archive.size(); ++size) {
        const Bytes cut(archive.begin(), archive.begin() + static_cast<std::ptrdiff_t>(size));
        CHECK(!game_archive::readFile(cut, "b.txt"));
    }
    // A repeat from before the start.
    Bytes tooFar = kPacked;
    tooFar[6] = 200;
    CHECK(!game_archive::unpack(tooFar));
}

} // namespace

int main() {
    RUN_TEST(unpacksRepeatedBytes);
    RUN_TEST(readsFilesByName);
    RUN_TEST(refusesDamagedFiles);
    return simple_test::finish();
}
