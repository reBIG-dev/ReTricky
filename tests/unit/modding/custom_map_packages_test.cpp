#include "retricky/modding/custom_map_packages.h"

#include "simple_test.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

using custom_map_packages::Map;
using custom_map_packages::readText;
using custom_map_packages::renamedFor;
using Bytes = std::vector<std::uint8_t>;

namespace {

const std::filesystem::path kMaps =
    std::filesystem::temp_directory_path() / "retricky_custom_map_packages_test";

void add(Bytes& bytes, std::size_t number, int size) {
    for (int shift = 8 * (size - 1); shift >= 0; shift -= 8) {
        bytes.push_back(static_cast<std::uint8_t>(number >> shift));
    }
}

void add(Bytes& bytes, const std::string& text) {
    bytes.insert(bytes.end(), text.begin(), text.end());
}

// An archive such as the game's: the list of the files, and then their contents, each
// from the next multiple of 128.
Bytes makeArchive(const std::vector<std::pair<std::string, std::string>>& files) {
    std::size_t listEnd = 6;
    for (const auto& [name, contents] : files) {
        listEnd += 6 + name.size() + 1;
    }

    Bytes archive;
    add(archive, 0xC0FB, 2);
    add(archive, listEnd - 4, 2);
    add(archive, files.size(), 2);
    std::size_t place = (listEnd + 127) / 128 * 128;
    for (const auto& [name, contents] : files) {
        add(archive, place, 3);
        add(archive, contents.size(), 3);
        add(archive, name + '\0');
        place = (place + contents.size() + 127) / 128 * 128;
    }

    for (const auto& [name, contents] : files) {
        archive.resize((archive.size() + 127) / 128 * 128);
        add(archive, contents);
    }
    return archive;
}

void addMap(const std::string& folder, const std::string& json) {
    const Bytes archive = makeArchive({{"data/models/custom.xbd", "course"}});
    std::filesystem::create_directories(kMaps / folder);
    std::ofstream(kMaps / folder / "custom.big", std::ios::binary)
        .write(reinterpret_cast<const char*>(archive.data()),
               static_cast<std::streamsize>(archive.size()));
    std::ofstream(kMaps / folder / "Slopesmith.json", std::ios::binary) << json;
}

void readsTheOutermostTexts() {
    const std::string json = R"({"textures": {"a.png": {"level": "GARI", "title": "no"}},)"
                             R"( "list": ["title"], "title" : "Tracked", "level": "SLAW"})";
    CHECK_EQUAL(readText(json, "title"), std::string("Tracked"));
    CHECK_EQUAL(readText(json, "level"), std::string("SLAW"));
    CHECK_EQUAL(readText(json, "author"), std::string());
    CHECK_EQUAL(readText(json, "list"), std::string());
    CHECK_EQUAL(readText("", "title"), std::string());
    CHECK_EQUAL(readText("{\"title\": \"unfinished", "title"), std::string());
}

void textsAreInTheGamesLetters() {
    CHECK_EQUAL(readText(R"({"a": "say \"hi\"\nnow"})", "a"), std::string("say \"hi\" now"));
    CHECK_EQUAL(readText("{\"a\": \"caf\xC3\xA9 \\u00e9\"}", "a"), std::string("caf\xE9 \xE9"));
    CHECK_EQUAL(readText("{\"a\": \"\xE6\xBB\x91\"}", "a"), std::string("?"));
}

void renamesTheFilesForACourse() {
    const std::string large(300, 'x');
    const Bytes archive = makeArchive({{"data/models/custom.xbd", "course"},
                                       {"data/models/custom_L.xsh", large},
                                       {"data/models/custom_sky.xsh", "sky"}});
    // Two of the endings come after six letters of the course's name at most.
    const Bytes expected = makeArchive({{"data/models/megaplex.xbd", "course"},
                                        {"data/models/megapl_L.xsh", large},
                                        {"data/models/megaplex_sky.xsh", "sky"}});
    const auto renamed = renamedFor("megaplex", archive);
    CHECK(renamed.has_value());
    CHECK(renamed == expected);
}

void refusesWhatIsNoMap() {
    CHECK(!renamedFor("gari", {}));
    CHECK(!renamedFor("gari", makeArchive({{"data/models/gari.xbd", "course"}})));

    // Cut off anywhere.
    const Bytes archive = makeArchive({{"data/models/custom.xbd", "course"}});
    for (std::size_t size = 0; size < archive.size(); ++size) {
        CHECK(!renamedFor("gari", std::span(archive).first(size)));
    }
}

void findsTheMaps() {
    CHECK(custom_map_packages::findMaps(kMaps / "missing").empty());

    addMap("b", R"({"title": "zebra", "author": "Me", "description": "Fast", "version": "1.2"})");
    addMap("c", R"({"level": "ALPINE"})");
    addMap("no-texts", "");
    std::ofstream(kMaps / "b" / "preview.png") << "a picture";
    std::filesystem::create_directories(kMaps / "empty");
    std::filesystem::create_directories(kMaps / "other");
    std::ofstream(kMaps / "other" / "custom.big") << "not an archive, but long enough to be one";
    std::ofstream(kMaps / "README.txt") << "not a folder";

    const std::vector<Map> maps = custom_map_packages::findMaps(kMaps);
    CHECK_EQUAL(maps.size(), std::size_t{3});
    if (maps.size() != 3) {
        return;
    }

    CHECK_EQUAL(maps[0].title, std::string("ALPINE"));
    CHECK_EQUAL(maps[0].author, std::string("Unknown"));
    CHECK(maps[0].preview.empty());
    CHECK_EQUAL(maps[1].title, std::string("no-texts"));

    CHECK_EQUAL(maps[2].title, std::string("zebra"));
    CHECK_EQUAL(maps[2].folder, std::string("b"));
    CHECK_EQUAL(maps[2].author, std::string("Me"));
    CHECK_EQUAL(maps[2].description, std::string("Fast"));
    CHECK_EQUAL(maps[2].version, std::string("1.2"));
    CHECK(maps[2].course == kMaps / "b" / "custom.big");
    CHECK(maps[2].preview == kMaps / "b" / "preview.png");
}

} // namespace

int main() {
    std::filesystem::remove_all(kMaps);
    RUN_TEST(readsTheOutermostTexts);
    RUN_TEST(textsAreInTheGamesLetters);
    RUN_TEST(renamesTheFilesForACourse);
    RUN_TEST(refusesWhatIsNoMap);
    RUN_TEST(findsTheMaps);
    std::filesystem::remove_all(kMaps);
    return simple_test::finish();
}
