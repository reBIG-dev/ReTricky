#include "retricky/textures/texture_pack.h"

#include "retricky/textures/bc7.h"

#include "texture_pack_lists.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <sstream>
#include <system_error>
#include <unordered_set>
#include <utility>

namespace retricky::textures {

namespace {

constexpr std::size_t kHashDigits = 16;

// How deep in a pack's folder its pictures are looked for, and how many files are
// looked at: a whole drive, put there by mistake, would take very long.
constexpr int kDeepestFolder = 4;
constexpr std::size_t kMostFiles = 100'000;

// The cache is not added to when the drive has less room than this.
constexpr std::uintmax_t kSpaceKeptFree = 2'000'000'000;

// ---- Making a picture look like the Xbox's ----

using Pixels = std::vector<std::uint32_t>;

constexpr int kColours = 3;

std::uint32_t channelOf(std::uint32_t pixel, int channel) {
    return (pixel >> (8 * channel)) & 0xFF;
}

std::uint32_t alphaOf(std::uint32_t pixel) {
    return pixel >> 24;
}

void correctBrightness(Pixels& pixels, Look look) {
    // How much brighter the Xbox's colours are, measured on all the textures.
    const float colourGain = look == Look::kScene ? 2.0f : 1.255f;
    constexpr float kAlphaGain = 255.0f / 128.0f; // 128 is solid on the PS2.
    std::array<std::uint32_t, 256> colour{};
    std::array<std::uint32_t, 256> alpha{};

    for (std::size_t value = 0; value < colour.size(); ++value) {
        const auto brighter = [value](float gain) {
            return static_cast<std::uint32_t>(
                std::min(static_cast<float>(value) * gain + 0.5f, 255.0f));
        };

        colour[value] = brighter(colourGain);
        alpha[value] = brighter(kAlphaGain);
    }

    for (std::uint32_t& pixel : pixels) {
        pixel = colour[channelOf(pixel, 0)] | colour[channelOf(pixel, 1)] << 8 |
                colour[channelOf(pixel, 2)] << 16 | alpha[alphaOf(pixel)] << 24;
    }
}

// The same picture at half the size. The more solid a pixel is, the more its
// colour counts, as the colour of a see-through one is not meant to be seen.
Picture halfTheSize(const Picture& larger) {
    Picture smaller;
    smaller.width = levelSide(larger.width, 1);
    smaller.height = levelSide(larger.height, 1);
    smaller.pixels.reserve(std::size_t{smaller.width} * smaller.height);

    for (std::uint32_t y = 0; y < smaller.height; ++y) {
        for (std::uint32_t x = 0; x < smaller.width; ++x) {
            std::uint32_t solid = 0;
            std::array<std::uint32_t, kColours> weighted{};
            std::array<std::uint32_t, kColours> plain{};
            for (std::uint32_t corner = 0; corner < 4; ++corner) {
                const std::uint32_t fromX = std::min(2 * x + corner % 2, larger.width - 1);
                const std::uint32_t fromY = std::min(2 * y + corner / 2, larger.height - 1);
                const std::uint32_t pixel =
                    larger.pixels[std::size_t{fromY} * larger.width + fromX];
                solid += alphaOf(pixel);

                for (int i = 0; i < kColours; ++i) {
                    const auto at = static_cast<std::size_t>(i);
                    weighted[at] += channelOf(pixel, i) * alphaOf(pixel);
                    plain[at] += channelOf(pixel, i);
                }
            }

            std::uint32_t result = (solid + 2) / 4 << 24;
            for (int i = 0; i < kColours; ++i) {
                const auto at = static_cast<std::size_t>(i);
                const std::uint32_t colour =
                    solid != 0 ? (weighted[at] + solid / 2) / solid : (plain[at] + 2) / 4;
                result |= colour << (8 * i);
            }

            smaller.pixels.push_back(result);
        }
    }

    return smaller;
}

// Gives see-through pixels the colours beside them: those of the picture at half
// the size, where they are filled in the same way, down to a single pixel. A
// half see-through pixel, at the edge of a leaf, gets half of that.
void colourSeeThroughPixels(Picture& picture) {
    if (picture.width == 1 && picture.height == 1) {
        return;
    }

    Picture smaller = halfTheSize(picture);
    colourSeeThroughPixels(smaller);
    for (std::uint32_t y = 0; y < picture.height; ++y) {
        for (std::uint32_t x = 0; x < picture.width; ++x) {
            std::uint32_t& pixel = picture.pixels[std::size_t{y} * picture.width + x];
            const std::uint32_t solid = alphaOf(pixel);
            if (solid == 255) {
                continue;
            }

            const std::uint32_t beside =
                smaller.pixels[std::size_t{std::min(y / 2, smaller.height - 1)} * smaller.width +
                               std::min(x / 2, smaller.width - 1)];
            std::uint32_t result = solid << 24;
            for (int i = 0; i < kColours; ++i) {
                result |= (channelOf(pixel, i) * solid + channelOf(beside, i) * (255 - solid)) / 255
                          << (8 * i);
            }

            pixel = result;
        }
    }
}

// ---- The player's files ----

// "" for a name that is not whole Unicode, which Windows allows.
std::string utf8(const std::filesystem::path& path) {
    try {
        const std::u8string text = path.u8string();
        return {text.begin(), text.end()};
    } catch (const std::system_error&) {
        return "";
    }
}

std::string extensionOf(const std::filesystem::path& file) {
    std::string extension = utf8(file.extension());
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
    return extension;
}

// Calls look for each picture file in a pack's folder and the folders in it, until look
// returns false.
void forEachPicture(const std::filesystem::path& folder,
                    const std::function<bool(const std::filesystem::path&)>& look) {
    std::error_code error;
    std::filesystem::recursive_directory_iterator files(
        folder, std::filesystem::directory_options::skip_permission_denied, error);

    std::size_t lookedAt = 0;
    for (; !error && files != std::filesystem::recursive_directory_iterator();
         files.increment(error)) {
        if (++lookedAt > kMostFiles) {
            return;
        }

        if (files.depth() >= kDeepestFolder) {
            files.disable_recursion_pending();
        }

        const std::string extension = extensionOf(files->path());
        if ((extension == ".dds" || extension == ".png") && !look(files->path())) {
            return;
        }
    }
}

bool isPs2Name(const std::string& name) {
    static const std::unordered_set<std::string> names = [] {
        std::unordered_set<std::string> all;
        for (const Ps2Texture& texture : ps2List()) {
            all.insert(texture.name);
        }
        return all;
    }();
    return names.contains(name);
}

bool isPack(const std::filesystem::path& folder) {
    bool found = false;
    forEachPicture(folder, [&found](const std::filesystem::path& file) {
        found = hashInFileName(file) != 0 || isPs2Name(utf8(file.stem()));
        return !found;
    });
    return found;
}

// ---- The cache ----

// A file in the cache is for the picture that was saved at the same moment as it says.
// Some drives only keep every second one.
bool isFor(const std::filesystem::path& cached, std::filesystem::file_time_type saved) {
    std::error_code missing;
    const auto time = std::filesystem::last_write_time(cached, missing);
    return !missing && std::chrono::abs(time - saved) <= std::chrono::seconds(2);
}

// Without the cache the picture is only slower to read, so it does not matter if this
// fails.
void saveInCache(const CompressedTexture& texture, const std::filesystem::path& cached,
                 std::filesystem::file_time_type saved) {
    std::error_code error;
    std::filesystem::create_directories(cached.parent_path(), error);
    const std::filesystem::space_info space = std::filesystem::space(cached.parent_path(), error);
    if (error || space.available < kSpaceKeptFree) {
        return;
    }

    // Under another name until it is whole.
    std::filesystem::path unfinished = cached;
    unfinished += ".unfinished";
    if (writeTextureFile(texture, unfinished)) {
        std::filesystem::last_write_time(unfinished, saved, error);
        if (!error) {
            std::filesystem::rename(unfinished, cached, error);
        }
    }
    std::filesystem::remove(unfinished, error);
}

std::optional<Picture> readPixels(const std::filesystem::path& file, const PngReader& readPng) {
    if (extensionOf(file) == ".png") {
        return readPng(file);
    }

    const std::optional<CompressedTexture> texture = readTextureFile(file);
    if (!texture) {
        return std::nullopt;
    }
    return Picture{texture->width, texture->height,
                   decode(texture->blocks, texture->width, texture->height)};
}

bool cardsCanRead(std::uint32_t width, std::uint32_t height) {
    return width != 0 && height != 0 && width % kBlockSide == 0 && height % kBlockSide == 0;
}

} // namespace

std::vector<Ps2Texture> readPs2List(std::string_view text) {
    std::vector<Ps2Texture> list;
    std::istringstream lines{std::string(text)};
    std::string line;
    while (std::getline(lines, line)) {
        std::istringstream words(line);
        Ps2Texture texture;
        std::string hash;
        std::string look;
        std::string cutout;

        if (line.starts_with('#') || !(words >> texture.name >> hash >> look)) {
            continue;
        }

        words >> cutout;
        texture.contentHash = hashInFileName(hash);
        texture.look = look == "menu" ? Look::kMenu : Look::kScene;
        texture.cutout = cutout == "cutout";
        if (texture.contentHash != 0) {
            list.push_back(std::move(texture));
        }
    }

    return list;
}

const std::vector<Ps2Texture>& ps2List() {
    static const std::vector<Ps2Texture> list =
        readPs2List({reinterpret_cast<const char*>(bl4ckh4nd_txt), sizeof(bl4ckh4nd_txt)});
    return list;
}

Pack readPack(const std::filesystem::path& folder, const std::vector<Ps2Texture>& list) {
    // If two files have the same name, the first by its path counts, so that it is the
    // same one every time.
    Pack pack;
    std::unordered_map<std::string, std::filesystem::path> byName;
    const auto keepFirst = [](std::filesystem::path& kept, const std::filesystem::path& file) {
        if (kept.empty() || file < kept) {
            kept = file;
        }
    };

    forEachPicture(folder, [&](const std::filesystem::path& file) {
        if (const std::uint64_t hash = hashInFileName(file)) {
            keepFirst(pack[hash].file, file);
        } else {
            keepFirst(byName[utf8(file.stem())], file);
        }
        return true;
    });

    for (const Ps2Texture& texture : list) {
        const auto file = byName.find(texture.name);
        if (file != byName.end()) {
            // A picture with the Xbox's name, if there is one, stays.
            pack.try_emplace(texture.contentHash, PackPicture{file->second, texture});
        }
    }

    return pack;
}

std::vector<std::string> packsIn(const std::filesystem::path& folder) {
    std::vector<std::string> names;
    std::error_code error;
    std::filesystem::directory_iterator folders(folder, error);
    for (; !error && folders != std::filesystem::directory_iterator(); folders.increment(error)) {
        std::error_code unreadable;
        if (folders->is_directory(unreadable) && isPack(folders->path())) {
            names.push_back(utf8(folders->path().filename()));
        }
    }

    std::sort(names.begin(), names.end());
    return names;
}

std::optional<CompressedTexture> readPicture(const PackPicture& picture, std::uint64_t contentHash,
                                             const std::filesystem::path& cache,
                                             const PngReader& readPng) {
    // Nothing has to be done to a file that was made for the Xbox's game.
    if (!picture.ps2 && extensionOf(picture.file) == ".dds") {
        std::optional<CompressedTexture> texture = readTextureFile(picture.file);
        if (texture && !cardsCanRead(texture->width, texture->height)) {
            return std::nullopt;
        }
        if (!texture || texture->levels > 1) {
            return texture;
        }
    }

    std::error_code missing;
    const auto saved = std::filesystem::last_write_time(picture.file, missing);
    if (missing) {
        return std::nullopt;
    }

    const std::filesystem::path cached = cache / (hashText(contentHash) + ".dds");
    if (isFor(cached, saved)) {
        if (std::optional<CompressedTexture> texture = readTextureFile(cached)) {
            return texture;
        }
    }

    std::optional<Picture> pixels = readPixels(picture.file, readPng);
    if (!pixels || !cardsCanRead(pixels->width, pixels->height)) {
        return std::nullopt;
    }
    CompressedTexture texture = prepare(std::move(*pixels), picture.ps2);
    saveInCache(texture, cached, saved);
    return texture;
}

CompressedTexture prepare(Picture picture, const std::optional<Ps2Texture>& ps2) {
    if (ps2) {
        correctBrightness(picture.pixels, ps2->look);
        if (ps2->cutout) {
            colourSeeThroughPixels(picture);
        }
    }

    // The smallest level is a 32nd of the size. That is as small as the game's own
    // levels go: smaller ones would make far trees and fences fade away.
    constexpr std::uint32_t kLevels = 6;
    CompressedTexture result;
    result.width = picture.width;
    result.height = picture.height;
    result.levels = 0;

    while (result.levels < kLevels) {
        const std::vector<std::uint8_t> blocks =
            encode(picture.pixels, picture.width, picture.height);
        result.blocks.insert(result.blocks.end(), blocks.begin(), blocks.end());
        ++result.levels;

        if (std::min(picture.width, picture.height) <= kBlockSide) {
            break; // Smaller ones would not fill a block.
        }

        picture = halfTheSize(picture);
    }

    return result;
}

std::string hashText(std::uint64_t contentHash) {
    std::array<char, kHashDigits + 1> digits{};
    std::snprintf(digits.data(), digits.size(), "%016llx",
                  static_cast<unsigned long long>(contentHash));
    return digits.data();
}

std::uint64_t hashInFileName(const std::filesystem::path& file) {
    const std::string digits = utf8(file.stem());
    std::uint64_t hash = 0;
    const auto [end, error] =
        std::from_chars(digits.data(), digits.data() + digits.size(), hash, 16);
    const bool whole = digits.size() == kHashDigits && end == digits.data() + digits.size();
    return error == std::errc() && whole ? hash : 0;
}

} // namespace retricky::textures
