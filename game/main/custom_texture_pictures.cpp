// See custom_texture_pictures.h.

#include "custom_texture_pictures.h"

#include "texture_bank.h"

#include "retricky/core/log.h"
#include "retricky/modding/mod_texts.h"

#include <algorithm>
#include <iterator>
#include <ranges>
#include <string>
#include <unordered_map>

namespace custom_texture_pictures {
namespace {

using custom_texture_packages::Bank;
using custom_texture_packages::Item;
using custom_texture_packages::Picture;
using Image = std::shared_ptr<const game_window::TextureImage>;

struct Replacement {
    const Item* item = nullptr;
    const Bank* bank = nullptr;
    const Picture* picture = nullptr;
    bool isRead = false;
    Image image; // Null if it could not be read.
};

// In the order they were put in use.
std::vector<const Item*> itemsInUse;
std::vector<std::shared_ptr<Replacement>> replacements;
std::unordered_map<std::uint64_t, std::vector<std::shared_ptr<Replacement>>> byHash;

bool contains(const std::vector<const Item*>& items, const Item* item) {
    return std::ranges::find(items, item) != items.end();
}

void add(const Item& item) {
    for (const Bank& bank : item.banks) {
        for (const Picture& picture : bank.pictures) {
            auto replacement = std::make_shared<Replacement>();
            replacement->item = &item;
            replacement->bank = &bank;
            replacement->picture = &picture;
            replacements.push_back(std::move(replacement));
        }
    }
}

void sortByHash() {
    byHash.clear();
    for (const std::shared_ptr<Replacement>& replacement : replacements) {
        for (const std::uint64_t hash : replacement->picture->hashes) {
            byHash[hash].push_back(replacement);
        }
    }
}

const Image& imageOf(Replacement& replacement) {
    if (!replacement.isRead) {
        replacement.isRead = true;
        replacement.image =
            texture_bank::readPicture(replacement.bank->file, replacement.picture->index);
        if (!replacement.image) {
            retricky::core::logWarning("custom-textures",
                                       "Picture " + std::to_string(replacement.picture->index) +
                                           " of " + mod_texts::utf8(replacement.bank->file) +
                                           " could not be read, so the game's own is shown");
        }
    }
    return replacement.image;
}

} // namespace

void use(const std::vector<const Item*>& items) {
    std::erase_if(itemsInUse, [&items](const Item* item) { return !contains(items, item); });
    std::erase_if(replacements, [&items](const std::shared_ptr<Replacement>& replacement) {
        return !contains(items, replacement->item);
    });

    for (const Item* item : items) {
        if (!contains(itemsInUse, item)) {
            itemsInUse.push_back(item);
            add(*item);
        }
    }
    sortByHash();
}

Image replacementFor(std::uint64_t hash, std::uint32_t width, std::uint32_t height) {
    const auto found = byHash.find(hash);
    if (found == byHash.end()) {
        return nullptr;
    }

    const auto isOrUnknown = [](std::uint32_t expected, std::uint32_t size) {
        return expected == 0 || expected == size;
    };
    for (const std::shared_ptr<Replacement>& replacement : found->second | std::views::reverse) {
        const Picture& picture = *replacement->picture;
        if (isOrUnknown(picture.gameWidth, width) && isOrUnknown(picture.gameHeight, height)) {
            if (const Image& image = imageOf(*replacement)) {
                return image;
            }
        }
    }
    return nullptr;
}

} // namespace custom_texture_pictures
