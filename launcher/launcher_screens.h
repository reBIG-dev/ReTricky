// The launcher's screens and what they show: the home screen with its menu,
// and the settings screen, whose rows change the game's settings file.
//
// The layout and look are in ui/launcher.rml and ui/launcher.rcss; this class
// fills in their data ("page", "rows", "note" and so on) and answers their
// clicks, keys and controller buttons.
#pragma once

#include "site_links.h"

#include "retricky/settings/game_settings.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>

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
        std::function<void()> chooseDisk; // Ask for a disc image and import it.
        std::function<void()> update;     // Install the newer release.
        std::function<void()> restart;    // Open the launcher again, updated.
        // Opens a web address in the player's browser.
        std::function<void(const std::string&)> openAddress;
    };

    // What a key or controller button asks for (see launcher_input.h).
    enum class Move { kUp, kDown, kLeft, kRight, kAccept, kBack, kPreviousTab, kNextTab };

    // settingsPath: the game's settings file, read now and written by Save.
    // releaseNotes: lines for the home screen's notes panel.
    LauncherScreens(std::filesystem::path settingsPath, std::vector<std::string> releaseNotes,
                    std::string quote, Actions actions);

    // The site buttons on the home screen. Call before connect.
    void setSiteLinks(std::vector<SiteLink> links);

    // Makes the data the screens show. Call before loading launcher.rml.
    bool connect(Rml::Context& context);

    // Shows a line at the bottom of the screen ("" hides it).
    void setStatus(const std::string& text);

    // Shows a screen: "home" or "settings".
    void showPage(const std::string& page);

    // Shows where the disk import is. Without an imported disk the Play
    // button says INSERT DISK and leads to the disk part of the Game tab.
    void showDisk(bool imported, bool working, int percent, const std::string& message);

    // Shows a line about an update ("" hides it), with a button: "Update now",
    // "Restart" or "" for none.
    void showUpdate(const std::string& text, const std::string& button);

    // A key or controller button. The first one shows which button is
    // chosen; after that each one moves or presses.
    void press(Move move);

    // The mouse moved: the chosen-button mark goes until the next key.
    void mouseMoved();

  private:
    // One choice for a setting: what the file holds, and what is shown.
    struct Choice {
        std::string value;
        std::string label;
    };
    // One setting, as shown on a row of the settings screen.
    struct Setting {
        std::string tab;  // "display" or "game"
        std::string name; // Shown on the row.
        std::string note; // Shown below the rows when pointed at.
        std::vector<Choice> choices;
        std::function<std::string(const settings::GameSettings&)> read;
        std::function<void(settings::GameSettings&, const std::string&)> write;
        bool slider = false;       // Shown as a slider instead of arrows.
        bool experimental = false; // Marked "(Experimental)" after the name.
    };
    // What a row shows.
    struct Row {
        std::string name;
        std::string value; // The chosen value's label.
        bool slider = false;
        int position = 0; // For sliders: the chosen value's place in the list,
        int last = 0;     // from 0 to last.
        bool experimental = false;
    };
    // One line of the Controls tab.
    struct Control {
        std::string action;
        std::string keyboard;
        std::string controller;
    };

    static std::vector<Setting> describeSettings();
    static std::vector<Control> describeControls();
    // The settings on the chosen tab, in order.
    std::vector<const Setting*> settingsOnTab() const;
    void fillRows();
    void chooseTab(const std::string& tab);
    void showChanges();
    void save();

    void change(int rowIndex, int step);
    void choose(int rowIndex, int choiceIndex);
    void play();
    void pointAt(int rowIndex);

    // Moving round the screen with keys: the buttons on the current screen,
    // as lines from top to bottom, each with its buttons from left to right.
    std::vector<std::vector<std::string>> focusLines() const;
    void setFocus(const std::string& name);
    void pressFocused();

    std::filesystem::path settingsPath_;
    settings::GameSettings values_; // As shown; written to the file by Save.
    settings::GameSettings saved_;  // As in the file.
    std::vector<Setting> settings_;
    Actions actions_;
    Rml::DataModelHandle model_;

    // Shown on the screens.
    std::string page_ = "home";
    std::string tab_ = "display";
    std::vector<Row> rows_;
    std::vector<Control> controls_;
    std::string note_;
    std::string status_;
    std::string quote_;
    std::vector<std::string> notes_;
    bool diskImported_ = false;
    std::string playLabel_;
    bool diskWorking_ = false;
    int diskPercent_ = 0;
    std::string diskMessage_;
    std::string updateText_;
    std::string updateButton_;
    std::vector<SiteLink> siteLinks_;
    bool unsaved_ = false;
    // The button chosen with keys or a controller, such as "play", "row2" or
    // "save"; "" while the mouse is used.
    std::string focus_;
};

} // namespace retricky::launcher
