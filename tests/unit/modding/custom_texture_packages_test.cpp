#include "retricky/modding/custom_texture_packages.h"

#include "simple_test.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace custom_texture_packages;

namespace {

const std::filesystem::path kMods =
    std::filesystem::temp_directory_path() / "retricky_custom_texture_packages_test";

constexpr const char* kFiles =
    R"("files": [{"target": "data/char/x.xsh", "file": "x.xsh", "textures": [)"
    R"({"index": 2, "gameWidth": 256, "gameHeight": 128, "keys": ["2a8053746b4c95b0", "1F"]}]}])";

void add(const std::string& folder, const std::string& json) {
    std::filesystem::create_directories(kMods / folder);
    std::ofstream(kMods / folder / "texture.json", std::ios::binary) << json;
}

void readsAPack() {
    add("packs/mine", R"({"title": "Mine", "author": "Me", "description": "All", "version": "1.1",)"
                      R"("packageFormat": 2, "type": "pack", "items": [)"
                      R"({"type": "skin", "rider": "brodi", "outfit": 1, "name": "Suit", )" +
                          std::string(kFiles) +
                          R"(}, {"type": "skin", "rider": "Brodi", "outfit": 0, )" + kFiles +
                          R"(}, {"type": "board", "rider": "zoe", "board": 12, )" + kFiles +
                          R"(}, {"type": "ui", )" + kFiles +
                          R"(}, {"type": "board", "rider": "mmm", "board": 1, )" + kFiles +
                          R"(}, {"type": "music", )" + kFiles + "}]}");
    const std::vector<Package> packages = findPackages(kMods);
    CHECK_EQUAL(packages.size(), std::size_t{1});
    if (packages.size() != 1) {
        return;
    }

    const Package& mine = packages[0];
    CHECK_EQUAL(mine.folder, std::string("mine"));
    CHECK_EQUAL(mine.author, std::string("Me"));
    CHECK_EQUAL(mine.version, std::string("1.1"));
    CHECK_EQUAL(mine.items.size(), std::size_t{5});
    if (mine.items.size() != 5) {
        return;
    }
    const Bank& bank = mine.items[0].banks.at(0);
    CHECK(bank.file == kMods / "packs" / "mine" / "x.xsh");
    CHECK_EQUAL(bank.pictures.at(0).index, 2);
    CHECK_EQUAL(bank.pictures[0].gameWidth, 256u);
    CHECK_EQUAL(bank.pictures[0].gameHeight, 128u);
    CHECK(bank.pictures[0].hashes == std::vector<std::uint64_t>({0x2a8053746b4c95b0, 0x1F}));

    const int brodi = *riderNumber("brodi");
    const int zoe = *riderNumber("zoe");
    CHECK_EQUAL(nameFor(mine, {Kind::kOutfit, brodi, 1}), std::string("Suit"));
    CHECK_EQUAL(nameFor(mine, {Kind::kBoard, zoe, 12}), std::string("Mine"));

    // The head goes with every outfit.
    CHECK(isFor(mine, {Kind::kOutfit, brodi, 5}));
    CHECK(!isFor(mine, {Kind::kOutfit, zoe, 1}));
    CHECK(isFor(mine, {Kind::kBoard, zoe, 12}));
    CHECK(!isFor(mine, {Kind::kBoard, zoe, 11}));
    CHECK(!mine.items[4].rider);
    CHECK(mine.category == ModCategory::kPacks);
    CHECK(isMadeFor(mine, {Kind::kOutfit, brodi, 1}));
    CHECK(!isMadeFor(mine, {Kind::kOutfit, brodi, 5}));
}

void readsTheFirstFormat() {
    add("boards/old",
        R"({"title": "Old", "rider": "mac", "outfit": 3, )" + std::string(kFiles) + "}");
    const std::vector<Package> packages = findPackages(kMods);
    CHECK(packages.size() == 1 && isFor(packages[0], {Kind::kBoard, *riderNumber("mac"), 3}));
}

void leavesOutWhatItCannotUse() {
    std::filesystem::create_directories(kMods / "ui" / "title"); // Not a package.
    add("skins/damaged", R"({"title": )");
    add("skins/no-pictures", R"({"title": "None", "rider": "mac", "outfit": 1, "files": []})");
    add("skins/outside", R"({"rider": "mac", "outfit": 1, "files": [{"file": "../x.xsh", )"
                         R"("textures": [{"index": 0, "keys": ["1"]}]}]})");
    CHECK(findPackages(kMods).empty());
    CHECK(findPackages(kMods / "missing").empty());
}

void run(void (*test)()) {
    std::filesystem::remove_all(kMods);
    test();
    std::filesystem::remove_all(kMods);
}

} // namespace

int main() {
    RUN_TEST([] { run(readsAPack); });
    RUN_TEST([] { run(readsTheFirstFormat); });
    RUN_TEST([] { run(leavesOutWhatItCannotUse); });
    return simple_test::finish();
}
