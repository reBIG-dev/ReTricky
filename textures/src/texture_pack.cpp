#include "retricky/textures/texture_pack.h"

#include "retricky/textures/bc7.h"

#include "texture_pack_lists.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <optional>
#include <sstream>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <utility>

namespace retricky::textures {

namespace {

constexpr const char* kExtension = ".dds";
constexpr std::size_t kHashDigits = 16;

// How deep in the player's folder the pack's files are looked for, and how many
// files are looked at: a whole drive, picked by mistake, would take very long.
constexpr int kDeepestFolder = 4;
constexpr std::size_t kMostFiles = 200'000;

// The room an import needs: about 700 MB, and some to spare.
constexpr std::uintmax_t kSpaceNeeded = 900'000'000;

// ---- Making a picture look like the Xbox's ----

using Pixels = std::vector<std::uint32_t>;

struct Picture {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    Pixels pixels;
};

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

// ---- The player's folder ----

using FilesByName = std::unordered_map<std::string, std::filesystem::path>;

std::string utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

// The files of a pack in a folder and the folders in it, by name.
FilesByName findFiles(const std::filesystem::path& folder) {
    FilesByName found;
    std::error_code error;
    std::filesystem::recursive_directory_iterator files(
        folder, std::filesystem::directory_options::skip_permission_denied, error);

    std::size_t lookedAt = 0;
    for (; !error && files != std::filesystem::recursive_directory_iterator();
         files.increment(error)) {
        if (++lookedAt > kMostFiles) {
            break;
        }

        if (files.depth() >= kDeepestFolder) {
            files.disable_recursion_pending();
        }

        if (files->path().extension() == kExtension) {
            found.emplace(utf8(files->path().stem()), files->path());
        }
    }

    return found;
}

} // namespace

std::vector<PackEntry> readPackList(std::string_view text) {
    std::vector<PackEntry> list;
    std::istringstream lines{std::string(text)};
    std::string line;
    while (std::getline(lines, line)) {
        std::istringstream words(line);
        PackEntry entry;
        std::string hash;
        std::string look;
        std::string cutout;

        if (line.starts_with('#') || !(words >> entry.file >> hash >> look)) {
            continue;
        }

        words >> cutout;
        entry.contentHash = hashInFileName(hash);
        entry.look = look == "menu" ? Look::kMenu : Look::kScene;
        entry.cutout = cutout == "cutout";
        if (entry.contentHash != 0) {
            list.push_back(std::move(entry));
        }
    }

    return list;
}

std::vector<PackEntry> bl4ckh4ndList() {
    return readPackList({reinterpret_cast<const char*>(bl4ckh4nd_txt), sizeof(bl4ckh4nd_txt)});
}

CompressedTexture convertTexture(const CompressedTexture& original, const PackEntry& entry) {
    Picture picture{original.width, original.height,
                    decode(original.blocks, original.width, original.height)};
    correctBrightness(picture.pixels, entry.look);
    if (entry.cutout) {
        colourSeeThroughPixels(picture);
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

std::string importedFileName(std::uint64_t contentHash) {
    std::array<char, kHashDigits + 1> digits{};
    std::snprintf(digits.data(), digits.size(), "%016llx",
                  static_cast<unsigned long long>(contentHash));
    return digits.data() + std::string(kExtension);
}

std::uint64_t hashInFileName(const std::filesystem::path& file) {
    const std::string digits = utf8(file.stem());
    std::uint64_t hash = 0;
    const auto [end, error] =
        std::from_chars(digits.data(), digits.data() + digits.size(), hash, 16);
    const bool whole = digits.size() == kHashDigits && end == digits.data() + digits.size();
    return error == std::errc() && whole ? hash : 0;
}

ImportResult importPack(const std::vector<PackEntry>& list, const std::filesystem::path& packFolder,
                        const std::filesystem::path& importedFolder, ImportProgress& progress) {
    ImportResult result;
    const FilesByName files = findFiles(packFolder);
    std::vector<std::pair<const PackEntry*, std::filesystem::path>> jobs;

    for (const PackEntry& entry : list) {
        const auto file = files.find(entry.file);
        if (file != files.end()) {
            jobs.emplace_back(&entry, file->second);
        } else {
            ++result.missing;
        }
    }

    if (jobs.empty()) {
        result.problem = "None of the pack's pictures are in that folder. Choose the folder you "
                         "unpacked it to.";
        return result;
    }

    std::filesystem::path importing = importedFolder;
    importing += ".importing";
    std::error_code error;
    std::filesystem::remove_all(importing, error); // Left from a stopped import.
    std::filesystem::create_directories(importing, error);
    if (error) {
        result.problem = "Could not make the folder " + utf8(importing) + ": " + error.message();
        return result;
    }
    const std::filesystem::space_info space = std::filesystem::space(importing, error);
    if (!error && space.available < kSpaceNeeded) {
        result.problem = "There is not enough room on the drive ReTricky is on: the pictures need "
                         "about 900 MB, and " +
                         std::to_string(space.available / 1'000'000) + " MB is free.";
        return result;
    }

    // Each worker takes the next picture until there are none left.
    progress.total = jobs.size();
    std::atomic<std::size_t> next = 0;
    std::atomic<std::size_t> imported = 0;
    std::atomic<std::size_t> unreadable = 0;
    std::atomic<bool> couldNotWrite = false;
    const auto work = [&] {
        for (std::size_t job = next++; job < jobs.size(); job = next++) {
            if (progress.stop || couldNotWrite) {
                return;
            }

            const auto& [entry, file] = jobs[job];
            const std::optional<CompressedTexture> original = readTextureFile(file);
            if (!original) {
                ++unreadable;
            } else if (writeTextureFile(convertTexture(*original, *entry),
                                        importing / importedFileName(entry->contentHash))) {
                ++imported;
            } else {
                couldNotWrite = true;
            }

            ++progress.done;
        }
    };

    std::vector<std::thread> workers;

    // One processor core is left for the launcher's window.
    const unsigned int cores = std::max(std::thread::hardware_concurrency(), 2u);
    for (unsigned int i = 0; i + 1 < cores; ++i) {
        workers.emplace_back(work);
    }

    for (std::thread& worker : workers) {
        worker.join();
    }

    result.imported = imported;
    result.unreadable = unreadable;
    if (couldNotWrite) {
        result.problem = "The pictures could not be saved. Is the drive full?";
    } else if (progress.stop) {
        result.problem = "The import was stopped.";
    } else if (result.imported == 0) {
        result.problem = "None of the pack's pictures could be read.";
    }

    if (result.problem.empty()) {
        std::filesystem::remove_all(importedFolder, error); // An earlier import.
        std::filesystem::rename(importing, importedFolder, error);
        if (error) {
            result.problem = "Could not finish the import: " + error.message() +
                             ". Close the game and try again.";
        }
    }

    if (!result.problem.empty()) {
        result.imported = 0;
        std::filesystem::remove_all(importing, error);
    }

    return result;
}

} // namespace retricky::textures
