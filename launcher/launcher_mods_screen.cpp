// The Mods screen's part of LauncherScreens: a tab for each kind of mod, what goes in its
// folder, and a button that opens the folder. ReTricky does not load these mods yet, so there
// is nothing to switch on or off (docs/launcher.md).

#include "launcher_screens.h"

#include "retricky/input/open_folder.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace retricky::launcher {

namespace {

struct ModTab {
    std::string_view folder; // In the mods folder. It is also the tab's name in ui/launcher.rml.
    const char* text;
};

// In the order of the tabs.
constexpr std::array kModTabs = {
    ModTab{"maps", "Maps will go here. They come to a later version of ReTricky."},
    ModTab{"skins", "Outfits for the riders will go here. They come to a later version of "
                    "ReTricky."},
    ModTab{"boards", "Boards will go here. They come to a later version of ReTricky."},
    ModTab{"music", "Music will go here. It comes to a later version of ReTricky, together with "
                    "the jukebox."},
    ModTab{"ui",
           "Mods for the menus and the race HUD will go here. They come to a later version of "
           "ReTricky.\nYour own title screen works already: put titlescreen.png in the "
           "folder title, and choose it in the settings, under Graphics."},
};

} // namespace

void LauncherScreens::bindMods(Rml::DataModelConstructor& constructor) {
    constructor.Bind("mod_tab", &modTab_);
    constructor.Bind("mod_text", &modText_);

    constructor.BindEventCallback("choose_mod_tab", [this](Rml::DataModelHandle, Rml::Event&,
                                                           const Rml::VariantList& values) {
        if (!values.empty()) {
            chooseModTab(values[0].Get<std::string>());
        }
    });
    constructor.BindEventCallback(
        "open_mods",
        [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { openModsFolder(); });
}

void LauncherScreens::chooseModTab(const std::string& name) {
    const auto tab = std::ranges::find(kModTabs, name, &ModTab::folder);
    if (tab == kModTabs.end()) {
        return;
    }
    modTab_ = name;
    modText_ = tab->text;
    if (model_) {
        model_.DirtyVariable("mod_tab");
        model_.DirtyVariable("mod_text");
    }
}

void LauncherScreens::nextModTab(int step) {
    const auto count = static_cast<int>(kModTabs.size());
    const auto tab = std::ranges::find(kModTabs, modTab_, &ModTab::folder);
    const auto place = static_cast<int>(tab - kModTabs.begin());
    chooseModTab(
        std::string(kModTabs[static_cast<std::size_t>((place + step + count) % count)].folder));
}

void LauncherScreens::openModsFolder() {
    // The mods folder is beside the user-data folder.
    setStatus(input::openFolder(settingsPath_.parent_path().parent_path() / "mods" / modTab_));
}

} // namespace retricky::launcher
