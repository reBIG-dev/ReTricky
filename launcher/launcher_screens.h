// The launcher's screens and what they show: the home screen with its menu,
// and the settings screen, whose rows change the game's settings file.
//
// The layout and look are in ui/launcher.rml and ui/launcher.rcss; this class
// fills in their data ("page", "rows", "note" and so on) and answers their
// clicks.
#pragma once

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
    };

    // settingsPath: the game's settings file, read now and written on every
    // change. releaseNotes: lines for the home screen's notes panel.
    LauncherScreens(std::filesystem::path settingsPath, std::vector<std::string> releaseNotes,
                    std::string quote, Actions actions);

    // Makes the data the screens show. Call before loading launcher.rml.
    bool connect(Rml::Context& context);

    // Shows a line at the bottom of the screen ("" hides it).
    void setStatus(const std::string& text);

    // Shows a screen: "home" or "settings".
    void showPage(const std::string& page);

    // Shows where the disk import is. Without an imported disk the Play
    // button says INSERT DISK and leads to the Disk tab.
    void showDisk(bool imported, bool working, int percent, const std::string& message);

    // Shows a line about an update ("" hides it), with a button: "Update now",
    // "Restart" or "" for none.
    void showUpdate(const std::string& text, const std::string& button);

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
    };
    // What a row shows.
    struct Row {
        std::string name;
        std::string value;
    };

    static std::vector<Setting> describeSettings();
    // The settings on the chosen tab, in order.
    std::vector<const Setting*> settingsOnTab() const;
    void fillRows();
    void save();

    void change(int rowIndex, int step);

    std::filesystem::path settingsPath_;
    settings::GameSettings values_;
    std::vector<Setting> settings_;
    Actions actions_;
    Rml::DataModelHandle model_;

    // Shown on the screens.
    std::string page_ = "home";
    std::string tab_ = "display";
    std::vector<Row> rows_;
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
};

} // namespace retricky::launcher
