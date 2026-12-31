// The Mods screen's part of LauncherScreens: puts what mod_list.h has on the screen, and
// answers its clicks, keys and controller buttons.

#include "launcher_screens.h"

#include "retricky/input/open_folder.h"
#include "retricky/settings/players_files.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace retricky::launcher {

namespace {

// The number after a name such as "modrow3", or nothing if it does not start like that.
std::optional<int> numberAfter(const std::string& name, const std::string& start) {
    if (!name.starts_with(start)) {
        return std::nullopt;
    }
    return std::stoi(name.substr(start.size()));
}

} // namespace

void LauncherScreens::bindMods(Rml::DataModelConstructor& constructor) {
    if (Rml::StructHandle<ModList::Tab> tab = constructor.RegisterStruct<ModList::Tab>()) {
        tab.RegisterMember("name", &ModList::Tab::name);
        tab.RegisterMember("label", &ModList::Tab::label);
    }
    constructor.RegisterArray<std::vector<ModList::Tab>>();

    if (Rml::StructHandle<ModList::Row> row = constructor.RegisterStruct<ModList::Row>()) {
        row.RegisterMember("heading", &ModList::Row::heading);
        row.RegisterMember("title", &ModList::Row::title);
        row.RegisterMember("details", &ModList::Row::details);
        row.RegisterMember("picture", &ModList::Row::picture);
        row.RegisterMember("on", &ModList::Row::on);
        row.RegisterMember("broken", &ModList::Row::broken);
        row.RegisterMember("highlighted", &ModList::Row::highlighted);
        row.RegisterMember("turn", &ModList::Row::turn);
    }
    constructor.RegisterArray<std::vector<ModList::Row>>();

    constructor.Bind("mod_tab", &modsShown_.tab);
    constructor.Bind("mod_tabs", &modsShown_.tabs);
    constructor.Bind("mods", &modsShown_.rows);
    constructor.Bind("mods_note", &modsShown_.note);
    constructor.Bind("mods_summary", &modsShown_.summary);
    constructor.Bind("mods_empty", &modsShown_.emptyText);
    constructor.Bind("mods_can_rotate", &modsShown_.canRotate);
    constructor.Bind("mods_highlighting", &modsShown_.isHighlighting);
    constructor.Bind("mods_rotating", &modsShown_.isRotating);
    constructor.Bind("mods_random", &modsShown_.isRandom);

    constructor.BindEventCallback("choose_mod_tab", [this](Rml::DataModelHandle, Rml::Event&,
                                                           const Rml::VariantList& values) {
        if (!values.empty()) {
            mods_.chooseTab(values[0].Get<std::string>());
            modTabChanged_ = true;
            showMods();
        }
    });

    // The buttons of the screen, by the names that they have in focus_.
    constructor.BindEventCallback("press_mods", [this](Rml::DataModelHandle, Rml::Event& event,
                                                       const Rml::VariantList& values) {
        event.StopPropagation(); // A box is in its row, which has a click of its own.
        if (!values.empty()) {
            pressOnMods(values[0].Get<std::string>());
        }
    });
}

void LauncherScreens::showMods() {
    modsShown_ = {mods_.tab(),        mods_.tabs(),      mods_.rows(),      mods_.note(),
                  mods_.summary(),    mods_.emptyText(), mods_.canRotate(), mods_.isHighlighting(),
                  mods_.isRotating(), mods_.isRandom()};
    for (const char* name :
         {"mod_tab", "mod_tabs", "mods", "mods_note", "mods_summary", "mods_empty",
          "mods_can_rotate", "mods_highlighting", "mods_rotating", "mods_random"}) {
        model_.DirtyVariable(name);
    }
    if (!mods_.isSaved()) {
        setStatus("Could not save which mods are on, in the user-data folder.");
    }
}

void LauncherScreens::nextModTab(int step) {
    mods_.nextTab(step);
    modTabChanged_ = true;
    showMods();
}

std::vector<std::vector<std::string>> LauncherScreens::focusLinesOfMods() const {
    std::vector<std::vector<std::string>> lines = {{"mod-tabs"}};
    for (std::size_t i = 0; i < mods_.rows().size(); ++i) {
        const ModList::Row& row = mods_.rows()[i];
        // One that is broken can still be reached, to read what is wrong with it.
        lines.push_back({(row.broken ? "modrow" : "modbox") + std::to_string(i)});
        if (row.canTurn && !row.broken) {
            lines.back().push_back("modrow" + std::to_string(i));
        }
    }

    if (mods_.isHighlighting()) {
        lines.push_back({"cancel-rotation", "set-rotation"});
    } else if (mods_.isRotating()) {
        lines.push_back({"numbered", "random", "end-rotation"});
    } else if (mods_.canRotate()) {
        lines.push_back({"set-rotation"});
    }
    lines.push_back({"open-mods", "refresh", "play"});
    return lines;
}

void LauncherScreens::pressOnMods(const std::string& name) {
    const ModList::InSettings before = mods_.inSettings();
    if (const std::optional<int> box = numberAfter(name, "modbox")) {
        mods_.toggle(*box);
    } else if (const std::optional<int> row = numberAfter(name, "modrow")) {
        // Where nothing can take turns, the whole row is the switch.
        const auto index = static_cast<std::size_t>(*row);
        if (index < mods_.rows().size() && mods_.rows()[index].canTurn) {
            mods_.highlight(*row);
        } else {
            mods_.toggle(*row);
        }
    } else if (name == "mod-tabs") {
        nextModTab(1);
    } else if (name == "set-rotation") {
        setModsInRotation();
    } else if (name == "cancel-rotation") {
        mods_.clearHighlights();
    } else if (name == "numbered" || name == "random") {
        mods_.setRandom(name == "random");
    } else if (name == "end-rotation") {
        mods_.endRotation();
    } else if (name == "open-mods") {
        openModsFolder();
    } else if (name == "refresh") {
        refreshMods();
    }

    if (!(mods_.inSettings() == before)) {
        useSettingsOfMods();
    } else {
        findSettingsAgain(); // Which camera presets can be chosen may have changed.
    }

    // The buttons for a rotation come and go with what was pressed.
    if (!focus_.empty() && name == focus_) {
        const std::vector<std::vector<std::string>> lines = focusLinesOfMods();
        const bool isThere = std::ranges::any_of(lines, [&name](const auto& line) {
            return std::ranges::find(line, name) != line.end();
        });
        if (!isThere) {
            setFocus(lines[lines.size() - 2].front());
        }
    }
    showMods();
}

// Other changes on the settings screen that are not saved yet stay as they are.
void LauncherScreens::useSettingsOfMods() {
    const auto take = [this](settings::GameSettings& values) {
        values.titleArtwork = mods_.inSettings().titleArtwork;
        values.cameraPreset = mods_.inSettings().cameraPreset;
    };
    take(values_);
    settings::GameSettings saved = saved_;
    take(saved);
    if (settings::writeGameSettings(saved, settingsPath_)) {
        saved_ = saved;
    } else {
        setStatus("Could not save the settings to " + settingsPath_.string());
    }

    findSettingsAgain();
}

void LauncherScreens::findSettingsAgain() {
    settings_ = settings::describeSettings(settings::findPlayersFiles(settingsPath_.parent_path()));
    showChanges();
}

void LauncherScreens::setModsInRotation() {
    if (mods_.setRotation()) {
        showDone("Rotation set. Another title screen takes its turn each time the game starts.");
    } else {
        setStatus("Highlight two or more title screens first: click their names.");
    }
}

void LauncherScreens::openModsFolder() {
    setStatus(input::openFolder(settings::modsFolder(settingsPath_.parent_path()) / mods_.tab()));
}

void LauncherScreens::refreshMods() {
    const std::size_t count = mods_.refresh(values_);
    showDone(count == 1 ? "1 mod found." : std::to_string(count) + " mods found.");
}

} // namespace retricky::launcher
