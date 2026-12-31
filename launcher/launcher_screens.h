// The launcher's screens and what they show: the bar along the top, the home
// screen with its Play button, the Community and Mods screens, and the settings screen, whose rows
// change the game's settings file.
//
// The layout and look are in ui/launcher.rml and ui/launcher.rcss; this class
// fills in their data ("page", "rows", "note" and so on) and answers their
// clicks, keys and controller buttons.
#pragma once

#include "community_screen.h"
#include "mod_list.h"
#include "site_links.h"
#include "whats_new.h"

#include "retricky/input/binding_capture.h"
#include "retricky/input/button_icons.h"
#include "retricky/settings/controls.h"
#include "retricky/settings/game_settings.h"
#include "retricky/settings/presets.h"
#include "retricky/settings/setting_list.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace retricky::launcher {

class LauncherScreens {
  public:
    struct Actions {
        // Starts the game. Returns "" if it started, otherwise why not.
        std::function<std::string()> play;
        std::function<void()> quit;       // Close the launcher.
        std::function<void()> chooseDisk; // The button of the disk part of the Misc tab.
        std::function<void()> update;     // Install the newer release.
        std::function<void()> restart;    // Open the launcher again, updated.
        // Opens a web address in the player's browser.
        std::function<void(const std::string&)> openAddress;
        CommunityScreen::Actions community;
    };

    // What a key or controller button asks for (see launcher_input.h).
    enum class Move { kUp, kDown, kLeft, kRight, kAccept, kBack, kClear, kPreviousTab, kNextTab };

    // settingsPath: the game's settings file, read now and written by Save.
    // icons: the pictures of the buttons on the Controls tab.
    // quote: shown above Play, or "".
    LauncherScreens(std::filesystem::path settingsPath, input::ButtonIcons& icons,
                    std::string quote, Actions actions);

    // The site buttons in the top bar. Call before connect.
    void setSiteLinks(std::vector<SiteLink> links);

    // The What's New box on the home screen. Can be called again with newer news.
    void setWhatsNew(WhatsNew news);

    // The screen with TrickyHub's mods and the Community Feed.
    CommunityScreen& community() {
        return community_;
    }

    // Makes the data the screens show. Call before loading launcher.rml.
    bool connect(Rml::Context& context);

    // Brings the screens up to date with their data. Use this instead of the
    // context's own Update.
    void update(Rml::Context& context);

    // Shows a notice at the bottom right until it is replaced ("" hides it).
    void setStatus(const std::string& text);

    // Shows a notice that something went well. It goes away by itself.
    void showDone(const std::string& text);

    // Shows for a while that the game is up to date. Only for when GitHub was
    // really asked.
    void showUpToDate();

    // Shows a screen: "home", "community", "mods" or "settings".
    void showPage(const std::string& page);

    // The screen on show.
    const std::string& page() const {
        return page_;
    }

    // How far the game is installed, for the disk part of the Misc tab.
    struct Installation {
        bool ready = false;   // The game can be played.
        bool copied = false;  // The disk's files are there.
        bool working = false; // Being installed now, this far:
        int percent = 0;
        std::string message;
        std::string button; // What the button there says.

        bool operator==(const Installation&) const = default;
    };

    // Shows how far the game is installed. Until it is, the Play button says
    // Insert Disk, Installing or Install (after a problem) and
    // leads to the disk part of the Misc tab.
    void showInstallation(const Installation& installation);

    // Looks again which texture packs and pictures of the player's there are to choose
    // from. Call when the player comes back to the window.
    void lookForFiles();

    // Shows a line about an update ("" hides it), with a button: "Update",
    // "Try again", "Restart" or "" for none.
    void showUpdate(const std::string& text, const std::string& button);

    // The game closed: reads the settings and presets again, as its own menu
    // (F1) can save them too.
    void gameClosed();

    // Whether settings were changed and not saved yet.
    bool hasUnsavedSettings() const {
        return unsaved_;
    }

    // A key or controller button. The first one shows which button is
    // chosen; after that each one moves or presses.
    void press(Move move);

    // While a new key or button is waited for on the Controls tab, looks at
    // the player's events first. Returns true if the event was for that.
    bool captureEvent(const SDL_Event& event);

    // Whether a new key or button is waited for.
    bool capturing() const {
        return capture_.waiting();
    }

    // Counts down the seconds of that wait. Call every frame.
    void updateCapture();

    // The mouse moved: the chosen-button mark goes until the next key.
    void mouseMoved();

  private:
    using Setting = settings::Setting;

    // What a row shows.
    struct Row {
        std::string name;
        std::string value; // The chosen value's label.
        bool slider = false;
        int position = 0; // For sliders: the chosen value's place in the list,
        int last = 0;     // from 0 to last.
        bool experimental = false;
        bool greyedOut = false; // Cannot be changed now.
        std::string heading;    // Shown above the row, or "".
        std::string icon;       // A picture beside the value (see RmlSdlRenderer), or "".
        bool isButton = false;  // The value is a button's text.
    };

    // One line of the Controls tab.
    struct ControlRow {
        std::string name;
        std::string icon; // Its picture (see RmlSdlRenderer), or "".
        std::string key;  // The texts shown for what is pressed.
        std::string button;
    };

    // One line of the Presets tab.
    struct PresetRow {
        std::string name;
        std::string state; // Such as "Empty".
        bool empty = true;
        bool replacing = false; // Save was pressed once: again replaces the preset.
        bool deleting = false;  // The same for Delete.
    };

    // The Mods screen (launcher_mods_screen.cpp).
    void bindMods(Rml::DataModelConstructor& constructor);
    void nextModTab(int step);
    void openModsFolder();
    void refreshMods();
    void setModsInRotation();
    void pressOnMods(const std::string& name);
    std::vector<std::vector<std::string>> focusLinesOfMods() const;

    // Shows the Mods screen as it is after a change, and says so if that was not saved.
    void showMods();
    // Saves what was chosen there that is a setting.
    void useSettingsOfMods();
    void findSettingsAgain(); // With the files the player has now.

    // What of mods_ is on the screen.
    struct ModsShown {
        std::string tab;
        std::vector<ModList::Tab> tabs;
        std::vector<ModList::Row> rows;
        std::string note;
        std::string summary;
        std::string emptyText;
        bool canRotate = false;
        bool isHighlighting = false;
        bool isRotating = false;
        bool isRandom = false;
    };

    // One message at the bottom right.
    struct Notice {
        std::string text;
        std::string icon;
    };

    void pressUpdate();
    void fillNotices();
    void hideOldNotices();

    // The bindings a cell of the Controls tab belongs to. Cells are named like
    // the buttons in focus_: "key3" and "pad3" are on row 3.
    settings::Bindings& bindingsOf(const std::string& cell);
    static bool isCell(const std::string& name);
    settings::Control controlOf(const std::string& cell) const;
    void fillControls();

    // A control's picture on the chosen controller, for RmlSdlRenderer; "" if there is none.
    std::string iconOf(settings::Control control);
    void startCapture(const std::string& cell);
    void bind(const std::string& cell, const std::string& inputName);
    void showWaiting(const std::string& cell);
    void useDefaults();
    void changeProfile(int step);
    void fillPresets();

    // Shows the preset's settings. Like any change, they are not saved yet.
    void loadPreset(int preset);

    // Keeps the settings as shown. Asks first if that would lose the old ones.
    void savePreset(int preset);

    // Empties the preset. Always asks first.
    void deletePreset(int preset);

    // Makes the preset's Save or Delete button ask for a second press.
    void askToReplace(int preset);
    void askToDelete(int preset);
    void stopAsking();
    void showPresets();

    // The settings on the chosen tab, in order.
    std::vector<const Setting*> settingsOnTab() const;
    void fillRows();
    void chooseTab(const std::string& tab);
    void showChanges();
    void save();

    void change(int rowIndex, int step);
    void choose(int rowIndex, int choiceIndex);
    // The next choice, or what the row's button does.
    void pressRow(int rowIndex);
    void play();
    void openFullNotes();
    void pointAt(int rowIndex);
    // The picture beside the settings goes with the row pointed at and its choice.
    void showPreview();

    // Moving round the screen with keys: the buttons on the current screen,
    // as lines from top to bottom, each with its buttons from left to right.
    std::vector<std::vector<std::string>> focusLines() const;
    // The button that is chosen first on the current screen.
    std::string firstFocus() const;
    void setFocus(const std::string& name);
    void pressFocused();

    std::filesystem::path settingsPath_;
    settings::GameSettings values_; // As shown; written to the file by Save.
    settings::GameSettings saved_;  // As in the file.
    settings::Presets presets_;
    int replacing_ = -1; // The preset that Save asks about, or -1.
    int deleting_ = -1;  // The same for Delete.
    input::ButtonIcons& icons_;
    std::vector<Setting> settings_;
    Actions actions_;
    Rml::DataModelHandle model_;

    // Shown on the screens.
    std::string page_ = "home";
    std::string tab_ = "display";
    std::vector<Row> rows_;
    std::vector<ControlRow> controls_;
    std::vector<PresetRow> presetRows_;
    CommunityScreen community_;
    ModList mods_;
    ModsShown modsShown_;
    bool modTabChanged_ = false; // Since the last update().
    std::string profile_;        // The controller profile's name.
    input::BindingCapture capture_;
    std::string waitingCell_; // The cell a key or button is waited for, or "".
    int secondsLeft_ = 0;     // Of that wait.
    std::string note_;
    std::string pointedAt_;      // The name of the setting pointed at last on this tab, or "".
    std::string preview_;        // The picture beside the settings, or "",
    std::string previewCaption_; // and the text below it.
    std::string status_;

    // When the notices go away, by SDL_GetTicks; 0 for a status that stays and
    // for an "up to date" that is not shown.
    std::uint64_t statusUntil_ = 0;
    std::uint64_t upToDateUntil_ = 0;
    std::vector<Notice> notices_;
    std::string quote_;
    Installation installation_;
    std::string playLabel_;
    std::string updateText_;
    std::string updateButton_;
    std::vector<SiteLink> siteLinks_;
    WhatsNew whatsNew_;
    bool newsChanged_ = false; // Since the last update().
    bool unsaved_ = false;
    bool updating_ = false;  // Inside update().
    bool tabChanged_ = true; // Since the last update().

    // The button chosen with keys or a controller, such as "play", "row2",
    // "key3" or "save"; "" while the mouse is used.
    std::string focus_;
};

} // namespace retricky::launcher
