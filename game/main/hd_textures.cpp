// See hd_textures.h.

#include "hd_textures.h"

#include "background_worker.h"

#include "retricky/core/log.h"
#include "retricky/textures/texture_pack.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>

namespace hd_textures {

namespace {

using Clock = std::chrono::steady_clock;
using game_window::TextureImage;
using PicturePointer = std::shared_ptr<const TextureImage>;

// When the textures read take more memory than this, those not drawn lately
// are forgotten, and read again when they are needed. A course with its riders
// needs about 100 MB.
constexpr std::size_t kMostMemory = std::size_t{512} << 20;
constexpr auto kUnused = std::chrono::seconds(5);

// How much is newly shown in one frame: a few textures.
constexpr std::size_t kMostNewInAFrame = std::size_t{4} << 20;

// A texture that has been drawn since the game started.
struct Drawn {
    bool reading = false;
    bool unreadable = false;
    bool shown = false;
    PicturePointer picture;
    Clock::time_point lastDrawn;
};

BackgroundWorker& finder() {
    static BackgroundWorker* only = new BackgroundWorker();
    return *only;
}

// A course has a few hundred textures. The first time, each takes a moment to prepare,
// so several threads share them; the game keeps at least half of the processor.
BackgroundWorker& readers() {
    constexpr unsigned int kMostThreads = 6;
    static BackgroundWorker* only =
        new BackgroundWorker(std::clamp(std::thread::hardware_concurrency() / 2, 1u, kMostThreads));
    return *only;
}

// Set once, before the game starts.
std::filesystem::path packsFolder;
std::filesystem::path cacheFolder;

// Shared between the thread that draws, the window's, which changes the pack, and the
// workers.
std::mutex mutex;
retricky::textures::Pack pack;
std::filesystem::path cache; // The pack's folder in cacheFolder.
int chosen = 0;              // Counts the choices of a pack: what was started for an earlier
                             // one is dropped.
std::unordered_map<std::uint64_t, Drawn> drawn;

// Only used on the thread that draws.
std::size_t newInThisFrame = 0;

// Looks through a pack, unless another one has been chosen since.
void findFiles(const std::string& name, int choice) {
    const std::filesystem::path folder =
        packsFolder / std::filesystem::path(std::u8string(name.begin(), name.end()));
    retricky::textures::Pack found = retricky::textures::readPack(folder);
    retricky::core::logInfo("textures", "The texture pack " + name + " has pictures for " +
                                            std::to_string(found.size()) +
                                            " of the game's textures");

    std::lock_guard lock(mutex);
    if (choice == chosen) {
        pack = std::move(found);
        cache = cacheFolder / folder.filename();
    }
}

std::optional<retricky::textures::Picture> readPng(const std::filesystem::path& file) {
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
    constexpr int kLargestSide = 8192;
    const std::u8string path = file.u8string();
    const Surface loaded(SDL_LoadPNG(std::string(path.begin(), path.end()).c_str()),
                         SDL_DestroySurface);
    if (!loaded || loaded->w > kLargestSide || loaded->h > kLargestSide) {
        return std::nullopt;
    }
    const Surface surface(SDL_ConvertSurface(loaded.get(), SDL_PIXELFORMAT_RGBA32),
                          SDL_DestroySurface);
    if (!surface) {
        return std::nullopt;
    }

    retricky::textures::Picture picture;
    picture.width = static_cast<std::uint32_t>(surface->w);
    picture.height = static_cast<std::uint32_t>(surface->h);
    picture.pixels.resize(std::size_t{picture.width} * picture.height);
    SDL_ConvertPixels(surface->w, surface->h, surface->format, surface->pixels, surface->pitch,
                      SDL_PIXELFORMAT_RGBA32, picture.pixels.data(), surface->w * 4);
    return picture;
}

// Call with the mutex locked.
void forgetUnused(Clock::time_point now) {
    std::size_t memory = 0;
    for (const auto& [hash, entry] : drawn) {
        memory += entry.picture ? entry.picture->compressed.size() : 0;
    }
    if (memory > kMostMemory) {
        std::erase_if(drawn, [now](const auto& entry) {
            return entry.second.picture && now - entry.second.lastDrawn > kUnused;
        });
    }
}

// Reads a picture, unless another pack has been chosen since.
void read(std::uint64_t contentHash, int choice) {
    retricky::textures::PackPicture source;
    std::filesystem::path packCache;
    {
        std::lock_guard lock(mutex);
        const auto found = pack.find(contentHash);
        if (choice != chosen || found == pack.end()) {
            return;
        }
        source = found->second;
        packCache = cache;
    }

    PicturePointer picture;
    if (auto texture = retricky::textures::readPicture(source, contentHash, packCache, readPng)) {
        auto image = std::make_shared<TextureImage>();
        image->width = texture->width;
        image->height = texture->height;
        image->levels = texture->levels;
        image->compressed = std::move(texture->blocks);
        picture = std::move(image);
    } else {
        const std::u8string name = source.file.filename().u8string();
        retricky::core::logWarning(
            "textures", "Could not use " + std::string(name.begin(), name.end()) +
                            ": the game's own texture is shown. A picture has to be a PNG or a DDS "
                            "with BC7, and its width and height multiples of 4");
    }

    std::lock_guard lock(mutex);
    if (choice != chosen) {
        return;
    }
    Drawn& entry = drawn[contentHash];
    entry.reading = false;
    entry.unreadable = !picture;
    entry.picture = std::move(picture);
    forgetUnused(Clock::now());
}

} // namespace

void setFolders(const std::filesystem::path& packs, const std::filesystem::path& caches) {
    packsFolder = packs;
    cacheFolder = caches;
}

void setPack(const std::string& name) {
    int choice = 0;
    {
        std::lock_guard lock(mutex);
        choice = ++chosen;
        pack.clear();
        drawn.clear();
    }
    if (!name.empty()) {
        finder().add([name, choice] { findFiles(name, choice); });
    }
}

PicturePointer replacementFor(std::uint64_t contentHash) {
    std::lock_guard lock(mutex);
    if (!pack.contains(contentHash)) {
        return nullptr;
    }

    Drawn& entry = drawn[contentHash];
    entry.lastDrawn = Clock::now();
    if (entry.reading || entry.unreadable) {
        return nullptr;
    }

    if (!entry.picture) {
        entry.reading = true;
        readers().add([contentHash, choice = chosen] { read(contentHash, choice); });
        return nullptr;
    }

    if (!entry.shown) {
        const std::size_t size = entry.picture->compressed.size();
        if (newInThisFrame != 0 && newInThisFrame + size > kMostNewInAFrame) {
            return nullptr; // In a later frame.
        }

        newInThisFrame += size;
        entry.shown = true;
    }

    return entry.picture;
}

void startFrame() {
    newInThisFrame = 0;
}

} // namespace hd_textures
