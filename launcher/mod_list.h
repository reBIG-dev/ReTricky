// What the Mods screen shows and does: the player's mods in one of the categories, which of
// them are on, and which take turns. Every change is saved at once, for the next time the
// game starts (mod_choices.h).
//
// This part knows nothing of how the screen looks: launcher_screens.cpp puts it in
// ui/launcher.rml.
#pragma once

#include "retricky/modding/mod_choices.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace retricky::launcher {

class ModList {
  public:
    struct Tab {
        std::string name;  // Such as "maps".
        std::string label; // Such as "Maps (12)".
    };

    struct Row {
        std::string title;
        std::string details; // Such as "v1.2 by TeamTricky".
        bool on = false;
        bool highlighted = false; // To be set in rotation.
        // Its number among those highlighted or in rotation, "Random", or "".
        std::string turn;
    };

    explicit ModList(const std::filesystem::path& userData);

    // Looks again which mods there are and which are on. Returns how many there are.
    std::size_t refresh();

    const std::vector<Tab>& tabs() const {
        return tabs_;
    }
    const std::string& tab() const {
        return tab_;
    }
    void chooseTab(const std::string& name);
    void nextTab(int step);

    // The mods on the chosen tab, and the text below them.
    const std::vector<Row>& rows() const {
        return rows_;
    }
    const std::string& summary() const {
        return summary_;
    }
    // Shown in place of the mods if there are none.
    const std::string& emptyText() const {
        return emptyText_;
    }

    // Switches a mod on or off.
    void toggle(int row);

    // Whether the mods on this tab can take turns. Only those for the menus can, as only one
    // of them can be on.
    bool canRotate() const {
        return canRotate_;
    }

    // Highlights a mod for the rotation, or no longer. If mods take turns already, those are
    // highlighted with the first one, to add to them.
    void highlight(int row);
    void clearHighlights();
    bool isHighlighting() const {
        return !highlighted_.empty();
    }

    // The highlighted mods take turns from now on, in the order they were highlighted in.
    // Returns false if there are fewer than two.
    bool setRotation();

    // Whether mods on this tab take turns, and whether at random or by their numbers.
    bool isRotating() const {
        return isRotating_;
    }
    bool isRandom() const {
        return isRandom_;
    }
    void setRandom(bool isRandom);
    void endRotation();

    // Whether the last change could be saved.
    bool isSaved() const {
        return isSaved_;
    }

  private:
    struct Mod {
        std::string folder;
        std::string title;
        std::string details;
    };
    struct Category {
        std::string name;  // As on the tab.
        std::string label; // "Maps",
        std::string one;   // and in a sentence: "map",
        std::string many;  // "maps".
        // Nothing for what the game cannot use yet.
        std::optional<ModCategory> category;
        std::vector<Mod> mods;
    };

    Category& chosen();
    const Mod* modAt(int row);
    mod_choices::Folders foldersOf(const Category& category) const;
    void save();
    void fill();
    std::string describe(const Category& category, std::size_t on,
                         const mod_choices::Rotation& rotation) const;

    std::filesystem::path mods_;
    mod_choices::Choices choices_;
    std::vector<Category> categories_;
    mod_choices::Folders highlighted_; // In the order they were highlighted in.
    bool isSaved_ = true;

    // Shown on the screen.
    std::string tab_ = "maps";
    std::vector<Tab> tabs_;
    std::vector<Row> rows_;
    std::string summary_;
    std::string emptyText_;
    bool canRotate_ = false;
    bool isRotating_ = false;
    bool isRandom_ = false;
};

} // namespace retricky::launcher
