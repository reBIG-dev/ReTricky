#include "custom_map_records.h"

#include "simple_test.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using custom_map_records::Block;
using custom_map_records::Records;

namespace {

const std::filesystem::path kFolder =
    std::filesystem::temp_directory_path() / "retricky_custom_map_records_test";
const std::filesystem::path kFile = kFolder / "saves" / "custom_map_records.json";

std::string contentsOf(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// Every byte is another one, and the first place of the first leaderboard is Eddie's.
Block makeBlock(std::uint8_t first) {
    Block block{};
    for (std::size_t i = 0; i < block.size(); ++i) {
        block[i] = static_cast<std::uint8_t>(first + i);
    }

    const std::string name("EDDIE\0\0\0\0\0\0\0", 12);
    std::copy(name.begin(), name.end(), block.begin());
    return block;
}

void thereAreNoneAtFirst() {
    const Records records(kFile);
    CHECK(records.find("SLAW-TRACKED") == nullptr);
    CHECK(!std::filesystem::exists(kFile));
}

void keepsThemForEachMap() {
    Records records(kFile);
    CHECK(records.keep("SLAW-TRACKED", "Tracked", makeBlock(1)));
    CHECK(records.keep("a \"map\" \\", "Caf\xE9", makeBlock(2)));
    CHECK(records.keep("SLAW-TRACKED", "Tracked", makeBlock(3)));

    const Records readAgain(kFile);
    const Block* tracked = readAgain.find("SLAW-TRACKED");
    const Block* other = readAgain.find("a \"map\" \\");
    CHECK(tracked != nullptr && *tracked == makeBlock(3));
    CHECK(other != nullptr && *other == makeBlock(2));
    CHECK(readAgain.find("Tracked") == nullptr);
}

void theFileCanBeReadByAPerson() {
    const std::string json = contentsOf(kFile);
    CHECK(json.find("\"title\": \"Tracked\"") != std::string::npos);
    CHECK(json.find("\"name\": \"EDDIE\"") != std::string::npos);
    CHECK(json.find("\"title\": \"Caf\xC3\xA9\"") != std::string::npos);
}

void whatCannotBeReadIsNotLost() {
    std::string json = contentsOf(kFile);
    json.replace(json.find("\"block\": \"") + 10, 2, "zz");
    std::ofstream(kFile, std::ios::binary) << json;

    const Records records(kFile);
    CHECK(records.find("SLAW-TRACKED") == nullptr);
    CHECK(records.find("a \"map\" \\") != nullptr);
    CHECK_EQUAL(contentsOf(kFolder / "saves" / "custom_map_records.damaged.json"), json);
}

void emptiedHasNoNamesOrValues() {
    // As in the game: times, scores, times.
    constexpr std::size_t kMoreIsBetter = 0x68;
    constexpr std::size_t kBoard = 0x6C;
    Block full = makeBlock(1);
    full[kMoreIsBetter] = 0;
    full[kBoard + kMoreIsBetter] = 1;
    full[2 * kBoard + kMoreIsBetter] = 0;

    const Block empty = custom_map_records::emptied(full);
    constexpr std::size_t kRider = 0xC;
    constexpr std::size_t kValue = 0x10;
    constexpr std::size_t kLastPlace = 2 * 0x6C + 4 * 0x14;
    CHECK_EQUAL(int{empty[0]}, 0);
    CHECK_EQUAL(int{empty[kLastPlace]}, 0);

    // Any score is better than none, and any time better than 59999 (0xEA5F).
    CHECK_EQUAL(int{empty[kBoard + kValue]}, 0);
    CHECK_EQUAL(int{empty[kValue]}, 0x5F);
    CHECK_EQUAL(int{empty[kValue + 1]}, 0xEA);
    CHECK_EQUAL(int{empty[kLastPlace + kValue]}, 0x5F);

    // The riders stay, and what follows the five places.
    CHECK_EQUAL(empty[kLastPlace + kRider], full[kLastPlace + kRider]);
    CHECK_EQUAL(empty.back(), full.back());
}

} // namespace

int main() {
    std::filesystem::remove_all(kFolder);
    RUN_TEST(thereAreNoneAtFirst);
    RUN_TEST(keepsThemForEachMap);
    RUN_TEST(theFileCanBeReadByAPerson);
    RUN_TEST(whatCannotBeReadIsNotLost);
    RUN_TEST(emptiedHasNoNamesOrValues);
    std::filesystem::remove_all(kFolder);
    return simple_test::finish();
}
