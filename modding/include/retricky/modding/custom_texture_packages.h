// Custom textures as they are in mods/skins, mods/boards, mods/ui and mods/packs: each
// package in a folder of its own, made by the texture tool, with
//   texture.json   its title, author, description, version and what it replaces
//   *.xsh          the game's own texture banks with the new pictures (see texture_bank.h)
//
// See docs/game/custom-textures.md.
#pragma once

#include "retricky/modding/mod_category.h"

#include <compare>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace custom_texture_packages {

// The riders, by the number that the game has for each, as its files spell them.
constexpr std::size_t kRiders = 12;
std::string_view riderName(int rider);
std::optional<int> riderNumber(std::string_view name);

enum class Kind {
    kOutfit,
    kBoard,
    kMenus, // Pictures in the menus, the race HUD and the loading screens.
};

// One of a rider's outfits or boards.
struct Place {
    Kind kind = Kind::kOutfit;
    int rider = 0;
    int number = 1; // From 1, as in the names of the game's files.

    auto operator<=>(const Place&) const = default;
};
constexpr int kOutfits = 7;
constexpr int kBoards = 12;

// A picture that takes the place of one of the game's.
struct Picture {
    int index = 0; // In the bank.

    // The game's picture: its size, or 0 if the package does not say, and the hashes of its
    // pixels (see content_hash.h). The game can have the same picture stored in two ways.
    std::uint32_t gameWidth = 0;
    std::uint32_t gameHeight = 0;
    std::vector<std::uint64_t> hashes;
};

struct Bank {
    std::filesystem::path file;
    std::vector<Picture> pictures;
};

// What a package has for one outfit or one board, or its pictures for the menus.
struct Item {
    Kind kind = Kind::kOutfit;
    std::optional<int> rider; // Nothing for one that cannot be chosen in the game.
    int number = 0;           // Of the outfit or board. Outfit 0: with every outfit.
    std::string name;         // Empty: the package's title.
    std::vector<Bank> banks;
};

// The texts are in the characters of the game's letters (see mod_texts.h).
struct Package {
    ModCategory category = ModCategory::kSkins; // Which folder of the mods folder it is in.
    std::string folder; // The name of its folder, in UTF-8, which tells packages apart.
    std::string title;
    std::string author; // Can be empty, and so can the next two.
    std::string description;
    std::string version;
    std::vector<Item> items;
};

// Whether this is for that outfit or board.
bool isFor(const Item& item, const Place& place);
bool isFor(const Package& package, const Place& place);

// Whether this one was drawn, not just the rider's head that goes with every outfit. A
// package with only a head is made for all of the rider's outfits.
bool isMadeFor(const Package& package, const Place& place);

// What the game shows as the name of that outfit or board with this package.
std::string nameFor(const Package& package, const Place& place);

// The packages in these folders of the mods folder, those for the menus last. The log says
// why one is left out.
std::vector<Package> findPackages(const std::filesystem::path& mods);

} // namespace custom_texture_packages
