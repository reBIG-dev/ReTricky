// See hd_textures.h.

#include "hd_textures.h"

#include "background_worker.h"

#include "retricky/core/log.h"
#include "retricky/textures/texture_file.h"
#include "retricky/textures/texture_pack.h"

#include <chrono>
#include <cstddef>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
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

BackgroundWorker& worker() {
    static BackgroundWorker* only = new BackgroundWorker();
    return *only;
}

// Shared between the thread that draws and the worker.
std::mutex mutex;
std::unordered_map<std::uint64_t, std::filesystem::path> files; // By the hash in their names.
std::unordered_map<std::uint64_t, Drawn> drawn;

// Only used on the thread that draws.
std::size_t newInThisFrame = 0;

void findFiles(const std::filesystem::path& textures) {
    std::unordered_map<std::uint64_t, std::filesystem::path> found;
    std::error_code error;
    std::filesystem::recursive_directory_iterator entries(textures, error);
    for (; !error && entries != std::filesystem::recursive_directory_iterator();
         entries.increment(error)) {
        // An import that was broken off leaves such a folder.
        if (entries->path().extension() == ".importing") {
            entries.disable_recursion_pending();
            continue;
        }

        if (const std::uint64_t hash = retricky::textures::hashInFileName(entries->path())) {
            found.emplace(hash, entries->path());
        }
    }

    if (!found.empty()) {
        retricky::core::logInfo("textures",
                                "Found " + std::to_string(found.size()) + " HD textures");
    }

    std::lock_guard lock(mutex);
    files = std::move(found);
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

void read(std::uint64_t contentHash, const std::filesystem::path& file) {
    PicturePointer picture;
    if (auto texture = retricky::textures::readTextureFile(file)) {
        auto image = std::make_shared<TextureImage>();
        image->width = texture->width;
        image->height = texture->height;
        image->levels = texture->levels;
        image->compressed = std::move(texture->blocks);
        picture = std::move(image);
    } else {
        retricky::core::logWarning("textures", "Could not read the HD texture " +
                                                   file.filename().string() +
                                                   ": the game's own is shown");
    }

    std::lock_guard lock(mutex);
    Drawn& entry = drawn[contentHash];
    entry.reading = false;
    entry.unreadable = !picture;
    entry.picture = std::move(picture);
    forgetUnused(Clock::now());
}

} // namespace

void setFolder(const std::filesystem::path& textures) {
    worker().add([textures] { findFiles(textures); });
}

void startFrame() {
    newInThisFrame = 0;
}

PicturePointer replacementFor(std::uint64_t contentHash) {
    std::lock_guard lock(mutex);
    const auto file = files.find(contentHash);
    if (file == files.end()) {
        return nullptr;
    }

    Drawn& entry = drawn[contentHash];
    entry.lastDrawn = Clock::now();
    if (entry.reading || entry.unreadable) {
        return nullptr;
    }

    if (!entry.picture) {
        entry.reading = true;
        worker().add([contentHash, path = file->second] { read(contentHash, path); });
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

} // namespace hd_textures
