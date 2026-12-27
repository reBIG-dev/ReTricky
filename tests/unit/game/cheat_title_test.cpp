#include "cheat_title.h"

#include "game_cheats.h"
#include "own_pictures.h"
#include "rider_stats.h"

#include "simple_test.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

// The rest of the game's program is a stand-in here.
namespace {
bool onCourse = false;
bool brokenRace = false;
float size = 1.0f;
std::vector<game_window::Vertex> drawn;
} // namespace

bool game_cheats::courseLoaded() {
    return onCourse;
}
bool rider_stats::raceHasBrokenStats() {
    return brokenRace;
}
bool game_window::hdHud() {
    return true;
}
float game_window::hudSize() {
    return size;
}
void game_window::drawTriangles(const DrawSettings& settings, std::vector<Vertex> triangles) {
    CHECK(settings.textures[0] != nullptr);
    drawn = std::move(triangles);
}
std::shared_ptr<const game_window::TextureImage> own_pictures::replacementFor(std::uint64_t) {
    return nullptr;
}

namespace {

constexpr std::size_t kCornersInLetter = 6;
constexpr std::size_t kLettersInTitle = 18; // The font below has no space.

void add(std::vector<std::uint8_t>& bytes, std::uint32_t value, int count) {
    for (int i = 0; i < count; ++i) {
        bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    }
}

// A game file with a font: capitals of 12 x 16 pixels, all at the same place in a
// picture of 32 x 16 pixels.
std::filesystem::path writeGameData() {
    constexpr std::uint32_t kListStart = 32;
    constexpr std::uint32_t kCapitals = 26;
    std::vector<std::uint8_t> bytes = {'F', 'N', 'T', 'F'};
    add(bytes, 0, 4);
    add(bytes, 0, 2);
    add(bytes, kCapitals, 2);
    add(bytes, 0, 4);
    add(bytes, 0, 4);
    add(bytes, kListStart, 4);
    add(bytes, 0, 4);
    add(bytes, kListStart + kCapitals * 12, 4);

    for (std::uint32_t i = 0; i < kCapitals; ++i) {
        add(bytes, 'A' + i, 2);
        add(bytes, 12, 1);
        add(bytes, 16, 1);
        add(bytes, 8, 2);
        add(bytes, 0, 2);
        add(bytes, 14, 1);
        add(bytes, 1, 1);
        add(bytes, 3, 1);
        add(bytes, 0, 1);
    }

    add(bytes, 0x7A, 4); // Four bits a pixel.
    add(bytes, 32, 2);
    add(bytes, 16, 2);
    add(bytes, 0, 8);
    bytes.resize(bytes.size() + 32 * 16 / 2, 0xFF);

    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / "retricky_cheat_title_test";
    std::filesystem::create_directories(folder / "data/fonts");
    std::ofstream file(folder / "data/fonts/title.ffn", std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    return folder;
}

void onlyShownInARaceWithTheCheatOn() {
    for (const bool course : {false, true}) {
        for (const bool cheat : {false, true}) {
            onCourse = course;
            brokenRace = cheat;
            drawn.clear();
            cheat_title::draw(false);
            CHECK_EQUAL(!drawn.empty(), course && cheat);
            CHECK_EQUAL(cheat_title::bottom() > 0.0f, course && cheat);
        }
    }
    drawn.clear();
    cheat_title::draw(true);
    CHECK(drawn.empty());
    CHECK_EQUAL(cheat_title::bottom(), 0.0f);
}

void staysInTheMiddleAboveWhatComesBelow() {
    onCourse = brokenRace = true;
    for (const float hudSize : {0.5f, 1.0f, 1.5f}) {
        size = hudSize;
        cheat_title::draw(false);
        CHECK_EQUAL(drawn.size(), 2 * kLettersInTitle * kCornersInLetter); // With the shadow.
        float lowest = 0;

        float first = 640;
        float last = 0;
        for (std::size_t i = drawn.size() / 2; i < drawn.size(); ++i) {
            first = std::min(first, drawn[i].x);
            last = std::max(last, drawn[i].x);
        }

        for (const game_window::Vertex& vertex : drawn) {
            lowest = std::max(lowest, vertex.y);
            CHECK(vertex.y >= 0.0f);
        }

        CHECK(std::abs((first + last) / 2 - 320.0f) < 1.0f);
        CHECK(lowest <= cheat_title::bottom());
    }

    size = 1.0f;
}

void readsTheLettersFromTheirPlaceInThePicture() {
    onCourse = brokenRace = true;
    cheat_title::draw(false);
    const game_window::Vertex& topLeft = drawn[0];
    const game_window::Vertex& bottomRight = drawn[2];
    CHECK_EQUAL(topLeft.texture[0].u, 8.0f / 32.0f);
    CHECK_EQUAL(topLeft.texture[0].v, 0.0f);
    CHECK_EQUAL(bottomRight.texture[0].u, 20.0f / 32.0f);
    CHECK_EQUAL(bottomRight.texture[0].v, 16.0f / 32.0f);
}

} // namespace

int main() {
    cheat_title::setGameData(writeGameData());
    RUN_TEST(onlyShownInARaceWithTheCheatOn);
    RUN_TEST(staysInTheMiddleAboveWhatComesBelow);
    RUN_TEST(readsTheLettersFromTheirPlaceInThePicture);
    return simple_test::finish();
}
