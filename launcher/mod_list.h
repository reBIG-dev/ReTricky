// What the Mods screen shows and does: the player's mods of each kind, which of them are on,
// and which title screens take turns. Every change is saved at once.
//
// ReTricky uses title screens and camera presets. Which title screen is on, and which camera preset
// is in use, are settings (settings/game_settings.h), so the settings screen says the same. Which
// camera presets can be chosen there, and which other mods are on, is kept in user-data/mods.json
// (mod_choices.h). The other mods can only be listed and switched so far, for the versions that
// use them. The screen says so.
//
// This part knows nothing of how the screen looks: launcher_mods_screen.cpp puts it in
// ui/launcher.rml.
#pragma once

#include "mod_finder.h"

#include "retricky/modding/mod_choices.h"
#include "retricky/settings/game_settings.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace retricky::launcher {

class ModList {
  public:
    struct Tab {
        std::string name;  // Such as "maps". It is also the name of its folder.
        std::string label; // Such as "Maps (12)".
    };

    struct Row {
        std::string heading; // Above the row, or "".
        std::string title;
        std::string details; // Such as "v1.2 by TeamTricky", or why it cannot be used.
        std::string picture; // Where it is in the mods folder, or "".
        bool on = false;
        bool broken = false;      // It cannot be switched on.
        bool canTurn = false;     // It can take turns with others.
        bool highlighted = false; // To be set in rotation.
        // Its number among those highlighted or in rotation, or "Random". "In use" for the camera
        // preset that the settings have. Otherwise "".
        std::string turn;
    };

    // The settings that are chosen here too, as in GameSettings.
    struct InSettings {
        std::string titleArtwork;
        std::string cameraPreset;

        bool operator==(const InSettings&) const = default;
    };

    explicit ModList(const std::filesystem::path& userData);

    // Looks again which mods there are and which are on. Returns how many there are.
    std::size_t refresh(const settings::GameSettings& settings);

    // With what was changed here. Whoever uses this saves them.
    const InSettings& inSettings() const {
        return inSettings_;
    }

    const std::vector<Tab>& tabs() const {
        return tabs_;
    }
    const std::string& tab() const {
        return tab_;
    }
    void chooseTab(const std::string& name);
    void nextTab(int step);

    // What the game does with the mods on the chosen tab, the mods, and the text below them.
    const std::string& note() const {
        return note_;
    }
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

    // Switches a mod on or off. Any number can be on, but only one title screen, so the others go
    // off. The camera presets that are on can be chosen in the settings. If the one in use is
    // switched off, the game's own cameras are used again.
    void toggle(int row);

    // Whether there are enough title screens on this tab to take turns.
    bool canRotate() const;

    // Highlights a title screen for the rotation, or no longer. If some take turns already,
    // those are highlighted with the first one, to add to them.
    void highlight(int row);
    void clearHighlights();
    bool isHighlighting() const {
        return !highlighted_.empty();
    }

    // The highlighted title screens take turns from now on, in the order they were
    // highlighted in. Returns false if there are fewer than two.
    bool setRotation();

    // Whether title screens take turns, on this tab, and whether at random or by their numbers.
    bool isRotating() const;
    bool isRandom() const;
    void setRandom(bool isRandom);

    // The one whose turn it was last stays on.
    void endRotation();

    // Whether the last change could be written to mods.json.
    bool isSaved() const {
        return isSaved_;
    }

  private:
    // The mods of one kind. The UI tab has several.
    struct Part {
        std::string tab;
        std::string heading;
        std::string one; // Such as "map".
        std::string many;
        ModCategory category;
        std::vector<FoundMod> mods;
    };
    struct Place {
        const Part* part;
        const FoundMod* mod;
    };

    std::vector<FoundMod> findTitles() const;
    std::vector<FoundMod> findCameras() const;
    AboutFolder aboutPreset(const std::string& name) const;
    std::vector<FoundMod> findPackages() const; // Once those two are found.
    const Part& titles() const;
    static mod_choices::Folders usable(const Part& part);
    std::optional<Place> placeOf(int row) const; // Nothing if it is broken.
    mod_choices::Rotation rotation() const;
    // The name of its file, or "", and what the screen calls one.
    std::string titleOn() const;
    std::string titleOf(const std::string& name) const;
    bool isOn(const Part& part, const FoundMod& mod) const;
    // Whether it is the camera preset that the settings have.
    bool isInUse(const Part& part, const FoundMod& mod) const;
    std::ptrdiff_t countOn(const Part& part) const;
    void toggleTitle(const std::string& name);
    void saveChoices();
    void fill();
    std::string describe() const;
    std::string describeUi() const;

    std::filesystem::path userData_;
    std::filesystem::path mods_;
    mod_choices::Choices choices_;
    InSettings inSettings_;
    std::vector<Part> parts_;
    mod_choices::Folders highlighted_; // In the order they were highlighted in.
    bool isSaved_ = true;

    // Shown on the screen.
    std::string tab_ = "maps";
    std::vector<Tab> tabs_;
    std::vector<Row> rows_;
    std::string note_;
    std::string summary_;
    std::string emptyText_;
};

} // namespace retricky::launcher
