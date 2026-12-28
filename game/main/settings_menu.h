// The settings menu inside the game, opened with F1. It has the launcher's
// settings (retricky/settings/setting_list.h) and changes them while the game
// runs, to compare them on the spot and take screenshots with F2. Like
// the launcher's settings screen it has the tabs of kTabs. On Controls the keys
// and controller buttons are changed too, and on Presets whole sets of settings
// are saved and loaded.
//
// The menu is drawn into a picture of its own with SDL's simple renderer and
// the small font built into SDL; the drawer puts it on top of the game (see
// FrameDrawer::showMenu). Everything here runs on the window's thread.
#pragma once

#include "retricky/input/binding_capture.h"
#include "retricky/input/button_icons.h"
#include "retricky/settings/controls.h"
#include "retricky/settings/game_settings.h"
#include "retricky/settings/presets.h"
#include "retricky/settings/setting_list.h"

#include <SDL3/SDL.h>

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace game_window {

class SettingsMenu {
  public:
    // settingsFile: read now, and written when the player saves.
    // gameData: the files from the disc, for pictures of the buttons.
    SettingsMenu(std::filesystem::path settingsFile, const std::filesystem::path& gameData);

    bool isOpen() const {
        return open_;
    }

    // Answers a key, mouse or controller event. Returns true if it was for
    // the menu, so the game should not get it.
    bool handleEvent(const SDL_Event& event, SDL_Window* window);

    // Changes an on or off setting, as if chosen in the menu.
    void flip(bool retricky::settings::GameSettings::*field);

    // How many pictures a second are shown now, for the frame rate setting.
    void setFrameRate(int picturesASecond);

    // The menu as it is now, for a window this many pixels high. While it is
    // closed: the frame rate, if the player wants that shown, or null. Also null
    // if it cannot be drawn.
    const SDL_Surface* picture(int windowHeight);

    // Counts up each time the picture changes.
    int pictureNumber() const {
        return pictureNumber_;
    }

    // Shows a line at the bottom of the menu, such as where a file was saved.
    void setMessage(const std::string& message);

    // For the names of screenshots: the chosen setting and its value, such as
    // "snow-look-ps2", while the menu is open; otherwise "".
    std::string chosenSettingForFileName() const;

  private:
    void handleKey(SDL_Keycode key);
    void handleSettingsKey(SDL_Keycode key);
    void handleControlsKey(SDL_Keycode key);
    void handlePresetsKey(SDL_Keycode key);
    void handleClick(float x, float y);
    void setOpen(bool open);

    // Looks again which files there are to choose from.
    void refreshSettings();
    bool isOnTab(std::string_view name) const;
    bool onControls() const;
    bool onPresets() const;

    // Shows the tab this many further on, going round at the ends.
    void turnTab(int steps);
    void showTab(std::size_t tab);
    void listTab(); // Fills onTab_.
    int rowCount() const;

    // Whether a row has a setting. The Controls tab has other rows below those,
    // and the Presets tab has only its presets.
    bool isSetting(int row) const;

    // Whether a heading is shown above a row, and the line a row is on with
    // the headings above it counted too.
    bool startsHeading(int row) const;
    int lineOf(int row) const;
    float topOf(int row) const; // In the menu's own pixels.

    // The setting on a row that has one.
    const retricky::settings::Setting& settingOn(int row) const;
    void moveTo(int row);
    void change(int step);
    void openChosenFolder();
    void useValues(const retricky::settings::GameSettings& values);
    void save();

    // The Controls tab. Below its settings is a row for the controller profile, and then
    // one for each control, with a key and a controller button.
    int profileRow() const;
    bool onProfile() const;
    void changeProfile(int step);
    // What a row below the profile's is for.
    retricky::settings::ShownControl shownControl(int row) const;
    retricky::settings::Control chosenControl() const;
    void bind(const std::string& input);
    void startCapture();
    void handleCapture(retricky::input::BindingCapture::Answer answer);
    void updateCapture();

    // The Presets tab: a row for each preset, with three buttons.
    enum class PresetButton { kLoad, kSave, kDelete };
    void pressPresetButton();
    void loadPreset(int preset);
    // Asks first if saving would lose a preset with other settings.
    void savePreset(int preset);
    // Always asks first.
    void deletePreset(int preset);
    void stopAsking();
    std::string presetButtonLabel(int preset, PresetButton button) const;

    // The chosen value's place in a setting's list of choices; 0 if the file
    // holds something else.
    int choiceOf(const retricky::settings::Setting& setting,
                 const retricky::settings::GameSettings& values) const;

    // size: in the menu's own pixels.
    bool makeCanvas(SDL_Point size, int scale);
    void draw();
    std::string frameRateText() const;
    void drawFrameRateSign();
    void drawTabs();
    void drawIcon(retricky::settings::Control control, const SDL_FRect& area);
    void drawSettings();
    void drawHelp();
    void drawControlsHelp();
    void drawRow(int row);
    void drawHeading(int row);
    void drawControls();
    void drawProfileRow();
    void drawControlRow(int row);
    void drawPresets();
    void drawPresetButton(int row, PresetButton button);
    void drawPresetsHelp();
    void drawInput(int row, retricky::settings::Device device, float x);

    // Draws text over several lines.
    void drawWrapped(const std::string& text, float y);

    struct DestroySurface {
        void operator()(SDL_Surface* surface) const {
            SDL_DestroySurface(surface);
        }
    };
    struct DestroyRenderer {
        void operator()(SDL_Renderer* renderer) const {
            SDL_DestroyRenderer(renderer);
        }
    };

    std::filesystem::path settingsFile_;
    std::vector<retricky::settings::Setting> settings_;
    retricky::settings::GameSettings values_; // As the game runs now.
    retricky::settings::GameSettings saved_;  // As in the file.
    retricky::settings::Presets presets_;
    std::string message_;
    std::size_t tab_ = 0;                                   // Its place in kTabs.
    std::vector<const retricky::settings::Setting*> onTab_; // From settings_.
    int chosen_ = 0;                                        // The row, counting from 0.
    retricky::settings::Device chosenDevice_ = retricky::settings::Device::kController;
    PresetButton chosenButton_ = PresetButton::kLoad;
    int replacing_ = -1; // The preset that Save asks about, or -1.
    int deleting_ = -1;  // The same for Delete.
    retricky::input::BindingCapture capture_;
    int secondsShown_ = 0; // Of the wait for a key or button.
    retricky::input::ButtonIcons icons_;
    bool open_ = false;
    int frameRate_ = 0;
    bool canDraw_ = true;

    std::unique_ptr<SDL_Surface, DestroySurface> canvas_;
    std::unique_ptr<SDL_Renderer, DestroyRenderer> pen_; // Draws on canvas_.
    int scale_ = 0;                                      // Canvas pixels for one of the menu's.
    bool changed_ = true;                                // Since it was last drawn.
    int pictureNumber_ = 0;
};

} // namespace game_window
