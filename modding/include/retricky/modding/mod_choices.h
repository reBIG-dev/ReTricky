// Which mods are on, and which of them take turns. The launcher's Mods screen changes
// this, and the game reads it when it starts. It is kept in user-data/mods.json.
//
// A mod is known by the name of its folder. "found" is always the folders there are in the
// category, in the order that the player sees them.
//
// See docs/game/mods.md.
#pragma once

#include "retricky/modding/mod_category.h"

#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace mod_choices {

using Folders = std::vector<std::string>;

// Mods that take turns: another one each time the game starts.
struct Rotation {
    Folders mods; // In the order of their numbers. Empty: nothing takes turns.
    bool isRandom = false;
    std::string last; // The one whose turn it was last, or "".
};

// Whose turn it is after the last one. At random it is never the same one twice, unless
// there is only one. "" if there are none.
std::string nextInRotation(const Rotation& rotation);

// Only one mod for the menus can be on at a time.
constexpr bool onlyOneIsOn(ModCategory category) {
    return category == ModCategory::kUi;
}

class Choices {
  public:
    // Reads the file, if there is one. Without it, every mod is on that can be.
    explicit Choices(std::filesystem::path file);

    // Reads the file again.
    void read();

    // Returns whether it could be written; the log says so if not.
    bool write() const;

    // Whether the mod is on, or takes turns with others.
    bool isOn(ModCategory category, const std::string& folder, const Folders& found) const;

    // Where only one can be on, the others go off. A mod that is switched off no longer
    // takes turns either.
    void setOn(ModCategory category, const std::string& folder, bool on, const Folders& found);

    // The mods that take turns, as far as they are found.
    Rotation rotation(ModCategory category, const Folders& found) const;
    void setRotation(ModCategory category, Folders mods, bool isRandom);

    // The mods stay on. Where only one can be on, that is the one whose turn it was last.
    void endRotation(ModCategory category);

    // For the game when it starts: the mods to use this time. Where mods take turns, that is
    // only the next one of them, which is written to the file.
    //
    // Outfits and boards take turns for each rider's outfit and board, which only the game
    // can tell (custom_textures.cpp). So this has all of those.
    std::set<std::string> startWith(ModCategory category, const Folders& found);

  private:
    struct OfCategory {
        std::set<std::string> off;
        // Only for where one can be on: that one, or "" for none. Nothing if the player has
        // not chosen yet.
        std::optional<std::string> on;
        Rotation rotation;
    };

    std::string theOneOn(const OfCategory& choices, const Folders& found) const;

    std::filesystem::path file_;
    std::map<ModCategory, OfCategory> choices_;
};

// The file, in the user-data folder.
std::filesystem::path choicesFile(const std::filesystem::path& userData);

} // namespace mod_choices
