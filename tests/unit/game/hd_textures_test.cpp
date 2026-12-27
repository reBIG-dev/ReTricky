#include "hd_textures.h"

#include "retricky/textures/bc7.h"
#include "retricky/textures/texture_file.h"

#include "simple_test.h"

#include <SDL3/SDL.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using game_window::TextureImage;
using PicturePointer = std::shared_ptr<const TextureImage>;

namespace {

constexpr std::uint64_t kTexture = 0x0123456789ABCDEF;
constexpr const char* kName = "0123456789abcdef";

const std::filesystem::path kFolder =
    std::filesystem::temp_directory_path() / "retricky_hd_textures_test";

// Asks for the replacement until it is as wide as wanted (0: until there is none), for a
// few seconds at most.
std::uint32_t widthAfterAWhile(std::uint32_t wanted) {
    std::uint32_t width = 0;
    for (int tries = 0; tries < 500; ++tries) {
        hd_textures::startFrame();
        const PicturePointer picture = hd_textures::replacementFor(kTexture);
        width = picture ? picture->width : 0;
        if (width == wanted) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return width;
}

void writePng(const std::filesystem::path& file, int size) {
    std::filesystem::create_directories(file.parent_path());
    SDL_Surface* picture = SDL_CreateSurface(size, size, SDL_PIXELFORMAT_RGBA32);
    SDL_SavePNG(picture, file.string().c_str());
    SDL_DestroySurface(picture);
}

void thePackCanBeChanged() {
    writePng(kFolder / "packs/One" / (std::string(kName) + ".png"), 16);

    const std::vector<std::uint32_t> pixels(32 * 32, 0xFF336699);
    std::filesystem::create_directories(kFolder / "packs/Two");
    retricky::textures::writeTextureFile({32, 32, 1, retricky::textures::encode(pixels, 32, 32)},
                                         kFolder / "packs/Two" / (std::string(kName) + ".dds"));

    hd_textures::setFolders(kFolder / "packs", kFolder / "cache");
    CHECK(hd_textures::replacementFor(kTexture) == nullptr);

    hd_textures::setPack("One");
    CHECK_EQUAL(widthAfterAWhile(16), 16u);
    CHECK(hd_textures::replacementFor(kTexture + 1) == nullptr);
    CHECK(std::filesystem::exists(kFolder / "cache/One" / (std::string(kName) + ".dds")));

    hd_textures::setPack("Two");
    CHECK_EQUAL(widthAfterAWhile(32), 32u);
    CHECK(hd_textures::replacementFor(kTexture)->levels > 1); // Smaller ones were added.

    hd_textures::setPack("");
    CHECK(hd_textures::replacementFor(kTexture) == nullptr);
}

} // namespace

int main() {
    std::filesystem::remove_all(kFolder);
    RUN_TEST(thePackCanBeChanged);
    std::filesystem::remove_all(kFolder);
    return simple_test::finish();
}
