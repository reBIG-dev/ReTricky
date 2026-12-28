// See own_pictures.h.

#include "own_pictures.h"

#include "background_worker.h"
#include "game_pictures.h"

#include "retricky/core/log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

namespace own_pictures {

namespace {

using Clock = std::chrono::steady_clock;
using game_window::TextureImage;
using PicturePointer = std::shared_ptr<const TextureImage>;

// Large enough for the largest of the game's pictures at 16 times the size.
constexpr int kLargestPicture = 8192;

constexpr const char* kOriginals = "originals";
constexpr const char* kLetters = "letters/"; // How the names of the letters start.
constexpr auto kTimeBetweenLooks = std::chrono::seconds(1);

// When the pictures read take more memory than this, those not drawn lately
// are forgotten, and read again when they are needed.
constexpr std::size_t kMostMemory = std::size_t{768} << 20;
constexpr auto kUnused = std::chrono::seconds(5);

std::string utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

std::string lowerCase(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
    return text;
}

// ---- Mip levels ----

std::uint32_t channelOf(std::uint32_t pixel, int channel) {
    return (pixel >> (8 * channel)) & 0xFF;
}

// The average of four pixels. The more solid ones count for more, as the
// colour of a see-through pixel is not meant to be seen.
std::uint32_t average(const std::array<std::uint32_t, 4>& pixels) {
    constexpr int kColours = 3;
    std::uint32_t solid = 0;
    for (const std::uint32_t pixel : pixels) {
        solid += channelOf(pixel, kColours);
    }

    std::uint32_t result = (solid + 2) / 4 << 24;
    for (int colour = 0; colour < kColours; ++colour) {
        std::uint32_t sum = 0;
        for (const std::uint32_t pixel : pixels) {
            sum += channelOf(pixel, colour) * (solid != 0 ? channelOf(pixel, kColours) : 1);
        }

        const std::uint32_t weight = solid != 0 ? solid : 4;
        result |= (sum + weight / 2) / weight << (8 * colour);
    }

    return result;
}

std::vector<std::uint32_t> halfTheSize(const std::vector<std::uint32_t>& pixels, std::size_t width,
                                       std::size_t height) {
    std::vector<std::uint32_t> smaller;
    smaller.reserve((width / 2) * (height / 2));
    for (std::size_t y = 0; y < height / 2; ++y) {
        for (std::size_t x = 0; x < width / 2; ++x) {
            const std::uint32_t* corner = &pixels[2 * y * width + 2 * x];
            smaller.push_back(average({corner[0], corner[1], corner[width], corner[width + 1]}));
        }
    }
    return smaller;
}

// Gives wholly see-through pixels the colour of the level below, which holds
// that of the shapes near them. Otherwise the black or white that a drawing
// program saves there shows as a rim around every shape.
void colourSeeThroughPixels(std::vector<std::uint32_t>& pixels, std::size_t width,
                            const std::vector<std::uint32_t>& smaller) {
    const std::size_t smallerWidth = width / 2;
    const std::size_t smallerHeight = smaller.size() / smallerWidth;
    for (std::size_t i = 0; i < pixels.size(); ++i) {
        if (pixels[i] >> 24 == 0) {
            const std::size_t x = std::min(i % width / 2, smallerWidth - 1);
            const std::size_t y = std::min(i / width / 2, smallerHeight - 1);
            pixels[i] = smaller[y * smallerWidth + x] & 0x00FFFFFF;
        }
    }
}

void addSmallerLevels(TextureImage& image, std::uint32_t smallestWidth) {
    std::size_t width = image.width;
    std::size_t height = image.height;
    while (width / 2 >= std::max(smallestWidth, 1u) && height > 1) {
        const std::vector<std::uint32_t>& larger =
            image.smallerLevels.empty() ? image.pixels : image.smallerLevels.back();
        std::vector<std::uint32_t> smaller = halfTheSize(larger, width, height);
        image.smallerLevels.push_back(std::move(smaller));
        width /= 2;
        height /= 2;
        ++image.levels;
    }

    for (std::size_t level = image.smallerLevels.size(); level > 0; --level) {
        colourSeeThroughPixels(level == 1 ? image.pixels : image.smallerLevels[level - 2],
                               image.width >> (level - 1), image.smallerLevels[level - 1]);
    }
}

BackgroundWorker& worker() {
    static BackgroundWorker* only = new BackgroundWorker();
    return *only;
}

// ---- The picture files ----

// A file as it was when it was looked at.
struct FileVersion {
    std::filesystem::path path;
    std::filesystem::file_time_type saved;
    std::uint32_t originalWidth = 0; // Of the game's picture it stands for.
    bool letters = false;

    bool operator==(const FileVersion&) const = default;
};
using FilesByHash = std::unordered_map<std::uint64_t, FileVersion>;

std::atomic<bool> picturesShown = false;
std::atomic<bool> lettersShown = false;

// Set once, before the game starts.
std::filesystem::path gameDataFolder;
std::filesystem::path playersFolder;
std::filesystem::path reTrickysLetters;

// Finds the picture files and which of the game's pictures they stand for.
// Only used on the worker thread.
class Finder {
  public:
    FilesByHash find() {
        FilesByHash found;
        addFrom(reTrickysLetters, kLetters, found);
        // Last, so that the player's take the place of the included ones.
        addFrom(playersFolder, "", found);
        return found;
    }

  private:
    // What has to be known about one of the game's pictures.
    struct Original {
        std::uint64_t contentHash = 0;
        std::uint32_t width = 0;
    };

    // start: what the names of the game's pictures have before that of a file in the folder.
    void addFrom(const std::filesystem::path& folder, const std::string& start,
                 FilesByHash& found) {
        std::error_code error;
        std::filesystem::recursive_directory_iterator files(folder, error);
        for (; !error && files != std::filesystem::recursive_directory_iterator();
             files.increment(error)) {
            const std::filesystem::path& path = files->path();
            if (files.depth() == 0 && path.filename() == kOriginals) {
                files.disable_recursion_pending();
                continue;
            }

            if (lowerCase(utf8(path.extension())) != ".png") {
                continue;
            }

            std::filesystem::path name = path.lexically_relative(folder);
            name.replace_extension();
            const std::u8string text = name.generic_u8string();
            const std::string originalName =
                start + lowerCase(std::string(text.begin(), text.end()));
            const std::optional<Original> original = originalNamed(originalName);
            std::error_code gone;

            const auto saved = std::filesystem::last_write_time(path, gone);
            if (original && !gone) {
                found[original->contentHash] = {path, saved, original->width,
                                                originalName.starts_with(kLetters)};
            }
        }
    }

    std::optional<Original> originalNamed(const std::string& name) {
        const auto known = originals_.find(name);
        if (known != originals_.end()) {
            return known->second;
        }

        std::optional<Original> original;
        const auto source =
            std::find_if(sources_.begin(), sources_.end(),
                         [&name](const auto& listed) { return listed.name == name; });
        if (source == sources_.end()) {
            retricky::core::logWarning("pictures", "None of the game's pictures is called " + name +
                                                       ": " + name + ".png is not used");
        } else if (const auto picture = reader_.read(*source)) {
            original = Original{picture->contentHash, picture->image.width};
        } else {
            retricky::core::logWarning("pictures", "The game's own " + name +
                                                       " could not be read: " + name +
                                                       ".png is not used");
        }

        originals_.emplace(name, original);
        return original;
    }

    std::vector<game_pictures::Source> sources_ = game_pictures::all();
    game_pictures::Reader reader_{gameDataFolder};
    std::map<std::string, std::optional<Original>> originals_; // Those looked up so far.
};

// A picture that has been drawn since the game started.
struct Drawn {
    std::optional<FileVersion> version; // The last one whose reading was started.
    bool reading = false;
    PicturePointer picture;
    std::size_t memory = 0;
    Clock::time_point lastDrawn;
};

// Shared between the thread that draws and the worker.
std::mutex mutex;
FilesByHash files;
std::unordered_map<std::uint64_t, Drawn> drawn;

// Only used on the thread that draws.
Clock::time_point nextLook;

void lookForFiles() {
    static Finder finder;
    FilesByHash found = finder.find();
    std::lock_guard lock(mutex);
    files = std::move(found);
}

std::size_t memoryOf(const TextureImage& image) {
    std::size_t pixels = image.pixels.size();
    for (const auto& level : image.smallerLevels) {
        pixels += level.size();
    }
    return pixels * sizeof(std::uint32_t);
}

// Call with the mutex locked.
void forgetUnused(Clock::time_point now) {
    std::size_t memory = 0;
    for (const auto& [hash, entry] : drawn) {
        memory += entry.memory;
    }
    if (memory > kMostMemory) {
        std::erase_if(drawn, [now](const auto& entry) {
            return !entry.second.reading && now - entry.second.lastDrawn > kUnused;
        });
    }
}

void readInto(std::uint64_t contentHash, const FileVersion& version) {
    std::optional<TextureImage> image = read(version.path, version.originalWidth);
    std::lock_guard lock(mutex);
    Drawn& entry = drawn[contentHash];
    entry.reading = false;
    // A file that cannot be read may be half saved: what was shown before
    // stays until the file changes again.
    if (image) {
        entry.memory = memoryOf(*image);
        entry.picture = std::make_shared<const TextureImage>(std::move(*image));
    }
    forgetUnused(Clock::now());
}

} // namespace

void setFolders(const std::filesystem::path& gameData, const std::filesystem::path& players,
                const std::filesystem::path& letters) {
    gameDataFolder = gameData;
    playersFolder = players;
    reTrickysLetters = letters;
}

std::optional<TextureImage> read(const std::filesystem::path& file, std::uint32_t smallestWidth) {
    const auto notUsed = [&file](const std::string& why) {
        retricky::core::logWarning("pictures", "Not using " + utf8(file) + ": " + why);
        return std::nullopt;
    };

    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
    const Surface loaded(SDL_LoadPNG(utf8(file).c_str()), SDL_DestroySurface);
    const Surface picture(loaded ? SDL_ConvertSurface(loaded.get(), SDL_PIXELFORMAT_RGBA32)
                                 : nullptr,
                          SDL_DestroySurface);
    if (!picture) {
        return notUsed(SDL_GetError());
    }

    const std::string size = std::to_string(picture->w) + " x " + std::to_string(picture->h);
    if (picture->w > kLargestPicture || picture->h > kLargestPicture) {
        return notUsed("it is " + size + " pixels, and can be at most " +
                       std::to_string(kLargestPicture) + " each way");
    }

    if (picture->w != picture->h) {
        retricky::core::logWarning("pictures", utf8(file) + " is " + size +
                                                   " pixels, and the game's own is square: it "
                                                   "will look stretched");
    }

    retricky::core::logInfo("pictures", "Showing " + utf8(file) + ", " + size);
    return withSmallerLevels(*picture, smallestWidth);
}

TextureImage withSmallerLevels(const SDL_Surface& picture, std::uint32_t smallestWidth) {
    TextureImage image;
    image.width = static_cast<std::uint32_t>(picture.w);
    image.height = static_cast<std::uint32_t>(picture.h);
    image.redrawn = true;
    image.pixels.resize(static_cast<std::size_t>(image.width) * image.height);
    SDL_ConvertPixels(picture.w, picture.h, picture.format, picture.pixels, picture.pitch,
                      SDL_PIXELFORMAT_RGBA32, image.pixels.data(), picture.w * 4);
    addSmallerLevels(image, smallestWidth);
    return image;
}

void setShown(bool pictures, bool letters) {
    picturesShown = pictures;
    lettersShown = letters;
}

PicturePointer replacementFor(std::uint64_t contentHash) {
    if (!picturesShown && !lettersShown) {
        return nullptr;
    }

    const Clock::time_point now = Clock::now();
    if (now >= nextLook) {
        nextLook = now + kTimeBetweenLooks;
        worker().add(lookForFiles);
    }

    std::lock_guard lock(mutex);
    const auto file = files.find(contentHash);
    if (file == files.end()) {
        drawn.erase(contentHash);
        return nullptr;
    }

    if (!(file->second.letters ? lettersShown : picturesShown)) {
        return nullptr;
    }

    Drawn& entry = drawn[contentHash];
    entry.lastDrawn = now;
    if (entry.version != file->second && !entry.reading) {
        entry.version = file->second;
        entry.reading = true;
        worker().add([contentHash, version = file->second] { readInto(contentHash, version); });
    }

    return entry.picture;
}

bool saveOriginals(const std::filesystem::path& gameData, const std::filesystem::path& pictures) {
    const std::filesystem::path folder = pictures / kOriginals;
    game_pictures::Reader reader(gameData);
    int saved = 0;
    int there = 0;
    int failed = 0;
    for (const game_pictures::Source& source : game_pictures::all()) {
        const std::filesystem::path file = folder / (source.name + ".png");
        std::error_code error;

        if (std::filesystem::exists(file, error)) {
            ++there; // The player may have drawn on it.
            continue;
        }

        std::optional<game_pictures::Picture> picture = reader.read(source);
        if (!picture) {
            retricky::core::logError("pictures",
                                     source.name + " was not found in the game's files");
            ++failed;
            continue;
        }

        std::filesystem::create_directories(file.parent_path(), error); // Saving says if it failed.
        TextureImage& image = picture->image;
        const int width = static_cast<int>(image.width);
        SDL_Surface* surface =
            SDL_CreateSurfaceFrom(width, static_cast<int>(image.height), SDL_PIXELFORMAT_RGBA32,
                                  image.pixels.data(), width * 4);
        if (surface != nullptr && SDL_SavePNG(surface, utf8(file).c_str())) {
            ++saved;
        } else {
            retricky::core::logError("pictures",
                                     "Could not save " + utf8(file) + ": " + SDL_GetError());
            ++failed;
        }

        SDL_DestroySurface(surface);
    }

    retricky::core::logInfo("pictures", "Saved " + std::to_string(saved) +
                                            " of the game's pictures in " + utf8(folder) + "; " +
                                            std::to_string(there) + " were there already, " +
                                            std::to_string(failed) + " failed");
    return failed == 0;
}

} // namespace own_pictures
