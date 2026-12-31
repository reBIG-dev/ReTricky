#include "settings_menu.h"

#include "live_settings.h"

#include "retricky/core/log.h"
#include "retricky/input/input_names.h"
#include "retricky/input/open_folder.h"

#include <algorithm>
#include <cctype>
#include <string_view>
#include <utility>

namespace game_window {

namespace settings = retricky::settings;
using retricky::input::BindingCapture;
using settings::Device;

namespace {

// Sizes in the menu's own pixels, which are drawn larger on large windows.
constexpr float kLetter = SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE; // Wide and high.
constexpr int kWidth = 512;
constexpr int kHeight = 460;
// The frame rate on its own, while the menu is closed.
constexpr int kSignWidth = 72;
constexpr int kSignHeight = 14;
constexpr float kMargin = 10;
constexpr float kTitleHeight = 24;
constexpr float kFirstRow = 30;
constexpr float kRowHeight = 12;
constexpr float kLineHeight = 10;
constexpr float kValueX = 248; // Where the values start, with an arrow at each end.
constexpr float kNextArrowX = kWidth - kMargin - kLetter;
constexpr float kIconWidth = 16;                      // On the Controls tab: the button's picture,
constexpr float kControlX = kMargin + kIconWidth + 4; // its name,
constexpr float kButtonX = 192;                       // its controller button
constexpr float kKeyX = 366;                          // and its key.
constexpr float kStateX = 120;                        // On the Presets tab: whether it is saved,
constexpr float kLoadX = 208;                         // and its three buttons.
constexpr float kSaveX = 304;
constexpr float kDeleteX = 400;
constexpr float kPresetButtonWidth = 88;

// At both ends of the tabs: the buttons that turn them.
constexpr SDL_FRect kPreviousTabIcon{6, 4, 30, 16};
constexpr SDL_FRect kNextTabIcon{kWidth - 6 - 30, 4, 30, 16};
constexpr float kTabsX = 40;

// How wide a tab is, with room on both sides of its name.
float tabWidth(const settings::Tab& tab) {
    return static_cast<float>(std::string_view(tab.label).size() + 2) * kLetter;
}

constexpr SDL_Color kBackground{24, 18, 12, 255};
constexpr SDL_Color kTitleBackground{240, 130, 10, 255};
constexpr SDL_Color kChosenBackground{92, 52, 8, 255};
constexpr SDL_Color kIconBackground{112, 100, 84, 255}; // Many buttons are black.
constexpr SDL_Color kTitleText{20, 12, 4, 255};
constexpr SDL_Color kText{235, 228, 215, 255};
constexpr SDL_Color kChangedText{255, 208, 64, 255};
constexpr SDL_Color kQuietText{170, 158, 140, 255};
constexpr SDL_Color kHeadingText{240, 130, 10, 255};
constexpr SDL_Color kGreyedOutText{98, 88, 76, 255};

void setColour(SDL_Renderer* pen, SDL_Color colour) {
    SDL_SetRenderDrawColor(pen, colour.r, colour.g, colour.b, colour.a);
}

void drawText(SDL_Renderer* pen, float x, float y, const std::string& text, SDL_Color colour) {
    setColour(pen, colour);
    SDL_RenderDebugText(pen, x, y, text.c_str());
}

void fill(SDL_Renderer* pen, const SDL_FRect& area, SDL_Color colour) {
    setColour(pen, colour);
    SDL_RenderFillRect(pen, &area);
}

// The key a controller's button stands for in the menu.
SDL_Keycode keyFor(Uint8 button) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP:
        return SDLK_UP;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
        return SDLK_DOWN;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
        return SDLK_LEFT;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
        return SDLK_RIGHT;
    case SDL_GAMEPAD_BUTTON_SOUTH:
        return SDLK_SPACE;
    case SDL_GAMEPAD_BUTTON_WEST:
        return SDLK_DELETE;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
        return SDLK_PAGEUP;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
        return SDLK_PAGEDOWN;
    case SDL_GAMEPAD_BUTTON_EAST:
    case SDL_GAMEPAD_BUTTON_NORTH: // Triangle goes back on the PS2.
        return SDLK_ESCAPE;
    case SDL_GAMEPAD_BUTTON_START:
        return SDLK_RETURN;
    default:
        return SDLK_UNKNOWN;
    }
}

// Small letters and digits, with one dash for anything else in between.
std::string forFileName(std::string_view text) {
    std::string name;
    for (const char character : text) {
        const auto letter = static_cast<unsigned char>(character);
        if (std::isalnum(letter) != 0) {
            name += static_cast<char>(std::tolower(letter));
        } else if (!name.empty() && name.back() != '-') {
            name += '-';
        }
    }

    while (!name.empty() && name.back() == '-') {
        name.pop_back();
    }

    return name;
}

} // namespace

SettingsMenu::SettingsMenu(std::filesystem::path settingsFile,
                           const std::filesystem::path& gameData)
    : settingsFile_(std::move(settingsFile)),
      values_(settings::readGameSettings(settingsFile_).settings), saved_(values_),
      presets_(settingsFile_), icons_(gameData, retricky::input::iconsFolder()) {
    refreshSettings();
    showTab(0);
}

bool SettingsMenu::handleEvent(const SDL_Event& event, SDL_Window* window) {
    const BindingCapture::Answer answer = capture_.handle(event);
    if (answer != BindingCapture::Answer::kNotMine) {
        handleCapture(answer);
        if (answer != BindingCapture::Answer::kClickedAway) {
            return true;
        }
    }

    if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_F1) {
        if (!event.key.repeat) {
            setOpen(!open_);
        }

        return true;
    }

    if (!open_) {
        return false;
    }

    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
        if (event.key.key == SDLK_TAB) {
            turnTab((event.key.mod & SDL_KMOD_SHIFT) != 0 ? -1 : 1);
        } else {
            handleKey(event.key.key);
        }

        return true;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        handleKey(keyFor(event.gbutton.button));
        return true;
    case SDL_EVENT_MOUSE_WHEEL:
        if (!capture_.waiting()) {
            moveTo(chosen_ - (event.wheel.y > 0 ? 1 : event.wheel.y < 0 ? -1 : 0));
        }

        return true;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        const float density = SDL_GetWindowPixelDensity(window);
        handleClick(event.button.x * density, event.button.y * density);
        return true;
    }
    default:
        return false;
    }
}

void SettingsMenu::handleKey(SDL_Keycode key) {
    switch (key) {
    case SDLK_UP:
        moveTo(chosen_ - 1);
        break;
    case SDLK_DOWN:
        moveTo(chosen_ + 1);
        break;
    case SDLK_PAGEUP:
        turnTab(-1);
        break;
    case SDLK_PAGEDOWN:
        turnTab(1);
        break;
    case SDLK_RETURN:
        save();
        break;
    case SDLK_BACKSPACE:
        useValues(saved_);
        setMessage("Back to the saved settings");
        break;
    case SDLK_ESCAPE:
        setOpen(false);
        break;
    default:
        if (isSetting(chosen_)) {
            handleSettingsKey(key);
        } else if (onPresets()) {
            handlePresetsKey(key);
        } else {
            handleControlsKey(key);
        }
        break;
    }
}

void SettingsMenu::handleSettingsKey(SDL_Keycode key) {
    if (settingOn(chosen_).folder) {
        if (key == SDLK_SPACE) {
            openChosenFolder();
        }
    } else if (key == SDLK_LEFT) {
        change(-1);
    } else if (key == SDLK_RIGHT || key == SDLK_SPACE) {
        change(1);
    }
}

void SettingsMenu::handleControlsKey(SDL_Keycode key) {
    if (onProfile()) {
        if (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_SPACE) {
            changeProfile(key == SDLK_LEFT ? -1 : 1);
        }

        return;
    }

    if (key == SDLK_LEFT || key == SDLK_RIGHT) {
        chosenDevice_ = key == SDLK_LEFT ? Device::kController : Device::kKeyboard;
        changed_ = true;
    } else if (key == SDLK_SPACE) {
        startCapture();
    } else if (key == SDLK_DELETE) {
        bind("");
    }
}

void SettingsMenu::handlePresetsKey(SDL_Keycode key) {
    if (key == SDLK_LEFT || key == SDLK_RIGHT) {
        const int next = static_cast<int>(chosenButton_) + (key == SDLK_LEFT ? -1 : 1);
        chosenButton_ =
            static_cast<PresetButton>(std::clamp(next, 0, static_cast<int>(PresetButton::kDelete)));
        stopAsking();
        message_.clear();
        changed_ = true;
    } else if (key == SDLK_SPACE) {
        pressPresetButton();
    }
}

// x and y: where in the window, in pixels. The menu is in its top left corner.
void SettingsMenu::handleClick(float x, float y) {
    if (scale_ == 0) {
        return;
    }

    x /= static_cast<float>(scale_);
    y /= static_cast<float>(scale_);
    if (x < 0 || x >= kWidth) {
        return;
    }

    if (y >= 0 && y < kTitleHeight) {
        if (x < kTabsX) {
            turnTab(-1);
        } else if (x >= kNextTabIcon.x) {
            turnTab(1);
        }

        float right = kTabsX;
        for (std::size_t tab = 0; tab < settings::kTabs.size(); ++tab) {
            const float left = right;
            right += tabWidth(settings::kTabs[tab]);
            if (x >= left && x < right) {
                showTab(tab);
                break;
            }
        }

        return;
    }

    if (y < kFirstRow) {
        return;
    }

    const int line = static_cast<int>((y - kFirstRow) / kRowHeight);
    int row = 0;
    while (row < rowCount() && lineOf(row) != line) {
        ++row;
    }

    if (row == rowCount()) {
        return; // A heading, or below the rows.
    }

    if (row != chosen_) {
        moveTo(row);
    }

    if (onPresets()) {
        if (x >= kLoadX) {
            chosenButton_ = x < kSaveX     ? PresetButton::kLoad
                            : x < kDeleteX ? PresetButton::kSave
                                           : PresetButton::kDelete;
            pressPresetButton();
        }
    } else if (!isSetting(row)) {
        if (onProfile()) {
            if (x < kButtonX) {
                changeProfile(x < kButtonX / 2 ? -1 : 1);
            }
        } else if (x >= kButtonX) {
            chosenDevice_ = x < kKeyX ? Device::kController : Device::kKeyboard;
            startCapture();
        }
    } else if (settingOn(row).folder) {
        if (x >= kValueX) {
            openChosenFolder();
        }
    } else if (x >= (kValueX + kNextArrowX) / 2) {
        change(1);
    } else if (x >= kValueX - kLetter) {
        change(-1);
    }
}

void SettingsMenu::setOpen(bool open) {
    open_ = open;
    if (open) {
        refreshSettings();
    }
    capture_.cancel();
    stopAsking();
    message_.clear();
    changed_ = true;
}

bool SettingsMenu::isOnTab(std::string_view name) const {
    return name == settings::kTabs[tab_].name;
}

bool SettingsMenu::onControls() const {
    return isOnTab("controls");
}

bool SettingsMenu::onPresets() const {
    return isOnTab("presets");
}

void SettingsMenu::turnTab(int steps) {
    const int count = static_cast<int>(settings::kTabs.size());
    showTab(static_cast<std::size_t>((static_cast<int>(tab_) + steps + count) % count));
}

void SettingsMenu::showTab(std::size_t tab) {
    tab_ = tab;
    listTab();
    chosen_ = 0;
    stopAsking();
    message_.clear();
    changed_ = true;
}

void SettingsMenu::listTab() {
    onTab_.clear();
    for (const settings::Setting& setting : settings_) {
        if (setting.tab == settings::kTabs[tab_].name) {
            onTab_.push_back(&setting);
        }
    }
}

void SettingsMenu::refreshSettings() {
    settings_ = settings::describeSettings(settings::findPlayersFiles(settingsFile_.parent_path()));
    listTab();
    changed_ = true;
}

const settings::Setting& SettingsMenu::settingOn(int row) const {
    return *onTab_[static_cast<std::size_t>(row)];
}

int SettingsMenu::rowCount() const {
    const int settingRows = static_cast<int>(onTab_.size());
    if (onControls()) {
        return settingRows + 1 + static_cast<int>(settings::kControlCount);
    }
    return onPresets() ? settings::kPresetCount : settingRows;
}

bool SettingsMenu::isSetting(int row) const {
    return row < static_cast<int>(onTab_.size());
}

int SettingsMenu::profileRow() const {
    return static_cast<int>(onTab_.size());
}

bool SettingsMenu::startsHeading(int row) const {
    return isSetting(row) &&
           settings::startsHeading(settingOn(row), row > 0 ? &settingOn(row - 1) : nullptr);
}

int SettingsMenu::lineOf(int row) const {
    int line = row;
    for (int above = 0; above <= row; ++above) {
        line += startsHeading(above) ? 1 : 0;
    }
    return line;
}

float SettingsMenu::topOf(int row) const {
    return kFirstRow + static_cast<float>(lineOf(row)) * kRowHeight;
}

void SettingsMenu::moveTo(int row) {
    const int rows = rowCount();
    chosen_ = (row + rows) % rows;
    if (replacing_ >= 0 || deleting_ >= 0) {
        stopAsking();
        message_.clear();
    }
    changed_ = true;
}

int SettingsMenu::choiceOf(const settings::Setting& setting,
                           const settings::GameSettings& values) const {
    const std::string value = setting.read(values);
    const auto found =
        std::find_if(setting.choices.begin(), setting.choices.end(),
                     [&value](const settings::Choice& choice) { return choice.value == value; });
    return found == setting.choices.end() ? 0 : static_cast<int>(found - setting.choices.begin());
}

void SettingsMenu::change(int step) {
    const settings::Setting& setting = settingOn(chosen_);
    if (!setting.canBeChanged(values_)) {
        return; // Its note says why.
    }
    const int choices = static_cast<int>(setting.choices.size());
    const int before = choiceOf(setting, values_);
    // Sliders stop at their ends; other settings go round.
    const int place = setting.slider ? std::clamp(before + step, 0, choices - 1)
                                     : (before + step + choices) % choices;
    settings::GameSettings values = values_;
    setting.write(values, setting.choices[static_cast<std::size_t>(place)].value);
    useValues(values);
    message_.clear();
}

void SettingsMenu::openChosenFolder() {
    const std::string problem = retricky::input::openFolder(
        settings::folderPath(*settingOn(chosen_).folder, settingsFile_.parent_path()));
    setMessage(problem.empty() ? "Opened the folder in another window" : problem);
}

void SettingsMenu::flip(bool settings::GameSettings::*field) {
    settings::GameSettings values = values_;
    values.*field = !(values.*field);
    useValues(values);
}

void SettingsMenu::useValues(const settings::GameSettings& values) {
    for (const settings::Setting& setting : settings_) {
        if (setting.read(values) != setting.read(values_)) {
            retricky::core::logInfo("menu", setting.name + ": " + setting.read(values));
        }
    }
    applyChanges(values_, values);
    values_ = values;
    changed_ = true;
}

void SettingsMenu::save() {
    if (settings::writeGameSettings(values_, settingsFile_)) {
        saved_ = values_;
        setMessage("Saved. The launcher shows these too.");
    } else {
        setMessage("Could not write the settings file");
    }
}

void SettingsMenu::pressPresetButton() {
    if (chosenButton_ == PresetButton::kLoad) {
        loadPreset(chosen_);
    } else if (chosenButton_ == PresetButton::kSave) {
        savePreset(chosen_);
    } else {
        deletePreset(chosen_);
    }
}

void SettingsMenu::stopAsking() {
    replacing_ = -1;
    deleting_ = -1;
}

void SettingsMenu::loadPreset(int preset) {
    stopAsking();
    if (!presets_[preset]) {
        setMessage(settings::presetName(preset) + " is empty: save one first");
        return;
    }
    useValues(*presets_[preset]);
    setMessage(settings::presetName(preset) + " loaded" +
               (values_ == saved_ ? "" : ". Enter keeps it for next time"));
}

void SettingsMenu::savePreset(int preset) {
    if (preset != replacing_ && presets_.wouldReplace(preset, values_)) {
        stopAsking();
        replacing_ = preset;
        setMessage("Press again to replace " + settings::presetName(preset));
        return;
    }
    stopAsking();
    setMessage(presets_.save(preset, values_) ? settings::presetName(preset) + " saved"
                                              : "Could not write the preset's file");
}

void SettingsMenu::deletePreset(int preset) {
    if (!presets_[preset]) {
        setMessage(settings::presetName(preset) + " is empty already");
        return;
    }
    if (preset != deleting_) {
        stopAsking();
        deleting_ = preset;
        setMessage("Press again to delete " + settings::presetName(preset));
        return;
    }
    stopAsking();
    setMessage(presets_.remove(preset) ? settings::presetName(preset) + " deleted"
                                       : "Could not delete the preset's file");
}

std::string SettingsMenu::presetButtonLabel(int preset, PresetButton button) const {
    switch (button) {
    case PresetButton::kLoad:
        return "Load";
    case PresetButton::kSave:
        return preset == replacing_ ? "Replace?" : "Save";
    case PresetButton::kDelete:
        return preset == deleting_ ? "Delete?" : "Delete";
    }
    return "";
}

bool SettingsMenu::onProfile() const {
    return onControls() && chosen_ == profileRow();
}

void SettingsMenu::changeProfile(int step) {
    settings::GameSettings values = values_;
    values.controllerProfile = settings::profileAfter(values.controllerProfile, step);
    useValues(values);
    message_.clear();
}

settings::ShownControl SettingsMenu::shownControl(int row) const {
    return settings::shownControls(
        values_.controllerProfile)[static_cast<std::size_t>(row - profileRow() - 1)];
}

settings::Control SettingsMenu::chosenControl() const {
    return shownControl(chosen_).control;
}

// Gives the chosen control an input; "" takes it away.
void SettingsMenu::bind(const std::string& input) {
    settings::GameSettings values = values_;
    settings::Bindings& bindings =
        chosenDevice_ == Device::kKeyboard ? values.keyboard : values.controller();
    bindings.swapIn(chosenControl(), input);
    retricky::core::logInfo("menu",
                            std::string(shownControl(chosen_).name) + " is now \"" + input + "\"");
    useValues(values);
    message_.clear();
}

void SettingsMenu::startCapture() {
    capture_.start(chosenDevice_);
    message_.clear();
    changed_ = true;
}

void SettingsMenu::handleCapture(BindingCapture::Answer answer) {
    switch (answer) {
    case BindingCapture::Answer::kChosen:
        bind(capture_.input());
        break;
    case BindingCapture::Answer::kReserved:
        setMessage("ReTricky needs that key itself: press another");
        break;
    case BindingCapture::Answer::kCancelled:
    case BindingCapture::Answer::kClickedAway:
        setMessage("Not changed");
        break;
    default:
        break;
    }
}

// Shows the seconds left to press something, and stops waiting after the last.
void SettingsMenu::updateCapture() {
    if (capture_.gaveUp()) {
        const bool noController = chosenDevice_ == Device::kController && !SDL_HasGamepad();
        setMessage(noController ? "No controller found: connect one first"
                                : "Nothing pressed: not changed");
    } else if (capture_.waiting() && capture_.secondsLeft() != secondsShown_) {
        secondsShown_ = capture_.secondsLeft();
        changed_ = true;
    }
}

void SettingsMenu::setMessage(const std::string& message) {
    message_ = message;
    changed_ = true;
}

std::string SettingsMenu::chosenSettingForFileName() const {
    if (!open_) {
        return "";
    }
    if (!isSetting(chosen_)) {
        return onPresets() ? "" : "controls";
    }
    const settings::Setting& setting = settingOn(chosen_);
    if (setting.folder) {
        return "";
    }
    const auto place = static_cast<std::size_t>(choiceOf(setting, values_));
    return forFileName(setting.name + " " + settings::labelOf(setting.choices[place], values_));
}

const SDL_Surface* SettingsMenu::picture(int windowHeight) {
    if (!canDraw_ || (!open_ && !values_.showFrameRate)) {
        return nullptr;
    }

    updateCapture();
    const int scale = std::max(1, windowHeight / kHeight);
    const SDL_Point size = open_ ? SDL_Point{kWidth, kHeight} : SDL_Point{kSignWidth, kSignHeight};
    const bool fits =
        canvas_ && scale == scale_ && canvas_->w == size.x * scale && canvas_->h == size.y * scale;
    if (!fits && !makeCanvas(size, scale)) {
        return nullptr;
    }

    if (changed_) {
        if (open_) {
            draw();
        } else {
            drawFrameRateSign();
        }

        changed_ = false;
        ++pictureNumber_;
    }

    return canvas_.get();
}

void SettingsMenu::setFrameRate(int picturesASecond) {
    if (picturesASecond != frameRate_) {
        frameRate_ = picturesASecond;
        changed_ = changed_ || values_.showFrameRate;
    }
}

bool SettingsMenu::makeCanvas(SDL_Point size, int scale) {
    pen_.reset();
    canvas_.reset(SDL_CreateSurface(size.x * scale, size.y * scale, SDL_PIXELFORMAT_RGBA32));
    pen_.reset(canvas_ ? SDL_CreateSoftwareRenderer(canvas_.get()) : nullptr);
    if (!pen_) {
        retricky::core::logWarning("menu",
                                   std::string("Could not draw the menu: ") + SDL_GetError());
        canDraw_ = false;
        setOpen(false);
        return false;
    }

    scale_ = scale;
    SDL_SetRenderScale(pen_.get(), static_cast<float>(scale), static_cast<float>(scale));
    changed_ = true;
    return true;
}

void SettingsMenu::draw() {
    SDL_Renderer* pen = pen_.get();
    setColour(pen, kBackground);
    SDL_RenderClear(pen);
    fill(pen, {0, 0, kWidth, kTitleHeight}, kTitleBackground);
    drawTabs();
    drawSettings();

    if (onControls()) {
        drawControls();
    }

    if (onPresets()) {
        drawPresets();
    }

    drawHelp();
    if (values_.showFrameRate) {
        const std::string text = frameRateText();
        drawText(pen, kWidth - kMargin - static_cast<float>(text.size()) * kLetter,
                 kHeight - 2 * kLineHeight - 4, text, kChangedText);
    }

    if (!(values_ == saved_)) {
        const std::string unsaved = "not saved";
        drawText(pen, kWidth - kMargin - static_cast<float>(unsaved.size()) * kLetter,
                 kHeight - kLineHeight - 4, unsaved, kChangedText);
    }

    SDL_RenderPresent(pen);
}

std::string SettingsMenu::frameRateText() const {
    return std::to_string(frameRate_) + " fps";
}

void SettingsMenu::drawFrameRateSign() {
    SDL_Renderer* pen = pen_.get();
    setColour(pen, kBackground);
    SDL_RenderClear(pen);
    const std::string text = frameRateText();
    drawText(pen, (kSignWidth - static_cast<float>(text.size()) * kLetter) / 2,
             (kSignHeight - kLetter) / 2, text, kChangedText);
    SDL_RenderPresent(pen);
}

void SettingsMenu::drawTabs() {
    SDL_Renderer* pen = pen_.get();
    drawIcon(settings::Control::kWhite, kPreviousTabIcon);
    drawIcon(settings::Control::kBlack, kNextTabIcon);
    float x = kTabsX;
    for (std::size_t tab = 0; tab < settings::kTabs.size(); ++tab) {
        const float width = tabWidth(settings::kTabs[tab]);
        if (tab == tab_) {
            fill(pen, {x, 4, width, kTitleHeight - 4}, kBackground);
        }
        drawText(pen, x + kLetter, kLetter + 1, settings::kTabs[tab].label,
                 tab == tab_ ? kChangedText : kTitleText);
        x += width;
    }
}

void SettingsMenu::drawSettings() {
    for (int row = 0; isSetting(row); ++row) {
        if (startsHeading(row)) {
            drawHeading(row);
        }
        drawRow(row);
    }
}

// The note on what is chosen, below the rows, and the keys at the bottom.
void SettingsMenu::drawHelp() {
    const float afterRows = topOf(rowCount() - 1) + kRowHeight + 6;
    if (onPresets()) {
        drawWrapped(
            "Save keeps all your settings as they are now, from every tab, the controls "
            "too. Load brings them back at once. Delete empties a preset. The launcher has the "
            "same presets.",
            afterRows);
        drawPresetsHelp();
        return;
    }

    if (!isSetting(chosen_)) {
        drawWrapped("Something already in use swaps places. F1, F2 and F10 stay as they are.",
                    afterRows);
        drawControlsHelp();
        return;
    }

    const settings::Setting& chosen = settingOn(chosen_);
    drawWrapped((chosen.experimental ? "(Experimental) " : "") + chosen.note, afterRows);
    SDL_Renderer* pen = pen_.get();
    constexpr float kHelp = kHeight - 2 * kLineHeight - 4;
    drawText(pen, kMargin, kHelp,
             message_.empty() ? (chosen.folder ? "Space or A: open   Tab: next tab"
                                               : "Arrows: change   Tab: next tab   F2: screenshot")
                              : message_,
             message_.empty() ? kQuietText : kChangedText);
    drawText(pen, kMargin, kHelp + kLineHeight, "Enter: save   Backspace: undo   F1: close",
             kQuietText);
}

void SettingsMenu::drawControls() {
    drawProfileRow();
    for (int row = profileRow() + 1; row < rowCount(); ++row) {
        drawControlRow(row);
    }
}

void SettingsMenu::drawControlsHelp() {
    SDL_Renderer* pen = pen_.get();
    constexpr float kHelp = kHeight - 3 * kLineHeight - 4;
    std::string line = onProfile() ? "Left and right: which controller you have"
                                   : "Arrows: choose   Space or A: change";
    if (capture_.waiting()) {
        line = capture_.secondsLeft() == 1
                   ? "Waiting: 1 second"
                   : "Waiting: " + std::to_string(capture_.secondsLeft()) + " seconds";
        line += chosenDevice_ == Device::kKeyboard ? "   B: cancel" : "   Escape: cancel";
    }

    const bool isHelp = message_.empty() && !capture_.waiting();
    drawText(pen, kMargin, kHelp, message_.empty() ? line : message_,
             isHelp ? kQuietText : kChangedText);
    drawText(pen, kMargin, kHelp + kLineHeight, "Delete or X: none   Backspace: undo", kQuietText);
    drawText(pen, kMargin, kHelp + 2 * kLineHeight, "Enter: save   Tab: next tab   F1: close",
             kQuietText);
}

void SettingsMenu::drawPresets() {
    SDL_Renderer* pen = pen_.get();
    for (int row = 0; row < settings::kPresetCount; ++row) {
        const float top = topOf(row);
        const float y = top + (kRowHeight - kLetter) / 2;

        if (row == chosen_) {
            fill(pen, {0, top, kWidth, kRowHeight}, kChosenBackground);
        }

        drawText(pen, kMargin, y, settings::presetName(row), kText);
        const std::string state = presets_.stateOf(row, values_);
        drawText(pen, kStateX, y, state, state == "In use" ? kChangedText : kQuietText);
        drawPresetButton(row, PresetButton::kLoad);
        drawPresetButton(row, PresetButton::kSave);
        drawPresetButton(row, PresetButton::kDelete);
    }
}

void SettingsMenu::drawPresetButton(int row, PresetButton button) {
    SDL_Renderer* pen = pen_.get();
    const float x = button == PresetButton::kLoad   ? kLoadX
                    : button == PresetButton::kSave ? kSaveX
                                                    : kDeleteX;

    const SDL_FRect area{x, topOf(row) + 1, kPresetButtonWidth, kRowHeight - 2};
    const bool chosen = row == chosen_ && button == chosenButton_;
    if (chosen) {
        fill(pen, area, kTitleBackground);
    }

    const std::string label = presetButtonLabel(row, button);
    const bool usable = button == PresetButton::kSave || presets_[row];
    drawText(pen, area.x + (area.w - static_cast<float>(label.size()) * kLetter) / 2, area.y + 1,
             label,
             chosen   ? kTitleText
             : usable ? kText
                      : kGreyedOutText);
}

void SettingsMenu::drawPresetsHelp() {
    SDL_Renderer* pen = pen_.get();
    constexpr float kHelp = kHeight - 2 * kLineHeight - 4;
    drawText(pen, kMargin, kHelp,
             message_.empty() ? "Arrows: choose   Space or A: press   Tab: next tab" : message_,
             message_.empty() ? kQuietText : kChangedText);
    drawText(pen, kMargin, kHelp + kLineHeight, "Enter: save   Backspace: undo   F1: close",
             kQuietText);
}

// The controller whose buttons are shown, and the names of the columns.
void SettingsMenu::drawProfileRow() {
    SDL_Renderer* pen = pen_.get();
    const float top = topOf(profileRow());
    const float y = top + (kRowHeight - kLetter) / 2;

    if (onProfile()) {
        fill(pen, {0, top, kButtonX - kLetter / 2, kRowHeight}, kChosenBackground);
    }

    const std::string label = settings::profileLabel(values_.controllerProfile);
    const bool changed = values_.controllerProfile != saved_.controllerProfile;
    constexpr float kNextX = kButtonX - 2 * kLetter;
    drawText(pen, kMargin, y, "<", kQuietText);
    drawText(pen, (kMargin + kNextX + kLetter - static_cast<float>(label.size()) * kLetter) / 2, y,
             label, changed ? kChangedText : kText);
    drawText(pen, kNextX, y, ">", kQuietText);
    drawText(pen, kButtonX, y, "Controller", kQuietText);
    drawText(pen, kKeyX, y, "Keyboard", kQuietText);
}

void SettingsMenu::drawControlRow(int row) {
    SDL_Renderer* pen = pen_.get();
    const float top = topOf(row);
    if (row == chosen_) {
        fill(pen, {0, top, kWidth, kRowHeight}, kChosenBackground);
    }
    const settings::ShownControl shown = shownControl(row);
    fill(pen, {kMargin, top, kIconWidth, kRowHeight}, kIconBackground);
    drawIcon(shown.control, {kMargin, top + 0.5f, kIconWidth, kRowHeight - 1});
    drawText(pen, kControlX, top + (kRowHeight - kLetter) / 2, shown.name, kText);
    drawInput(row, Device::kController, kButtonX);
    drawInput(row, Device::kKeyboard, kKeyX);
}

// Draws the picture of a control on the chosen controller, as large as fits.
void SettingsMenu::drawIcon(settings::Control control, const SDL_FRect& area) {
    const std::string& profile = values_.controllerProfile;
    SDL_Surface* icon = icons_.picture(profile, icons_.nameFor(profile, control));
    if (icon == nullptr) {
        return;
    }
    SDL_FlushRenderer(pen_.get()); // The icon goes straight onto the canvas, on top.
    const auto scale = static_cast<float>(scale_);
    retricky::input::drawFitted(icon, canvas_.get(),
                                {static_cast<int>(area.x * scale), static_cast<int>(area.y * scale),
                                 static_cast<int>(area.w * scale),
                                 static_cast<int>(area.h * scale)});
}

// Draws what is pressed for a row's control on one device.
void SettingsMenu::drawInput(int row, Device device, float x) {
    SDL_Renderer* pen = pen_.get();
    const bool isKey = device == Device::kKeyboard;
    const settings::Control control = shownControl(row).control;
    const std::string& now = (isKey ? values_.keyboard : values_.controller())[control];
    const std::string& saved = (isKey ? saved_.keyboard : saved_.controller())[control];
    const float width = (isKey ? static_cast<float>(kWidth) : kKeyX) - x - kLetter / 2;
    const float top = topOf(row);

    const bool chosen = row == chosen_ && device == chosenDevice_;
    if (chosen) {
        fill(pen, {x - kLetter / 2, top, width + kLetter / 2, kRowHeight}, kTitleBackground);
    }
    std::string text = isKey ? retricky::input::inputLabel(device, now)
                             : retricky::input::buttonLabel(values_.controllerProfile, now);
    if (chosen && capture_.waiting()) {
        text = isKey ? "Press key" : "Press a button";
    }
    text.resize(std::min(text.size(), static_cast<std::size_t>(width / kLetter)));
    const SDL_Color colour = chosen ? kTitleText : now != saved ? kChangedText : kText;
    drawText(pen, x, top + (kRowHeight - kLetter) / 2, text, colour);
}

// The heading goes on the line above the row.
void SettingsMenu::drawHeading(int row) {
    const float top = topOf(row) - kRowHeight;
    drawText(pen_.get(), kMargin, top + (kRowHeight - kLetter) / 2, settingOn(row).heading,
             kHeadingText);
}

void SettingsMenu::drawRow(int row) {
    SDL_Renderer* pen = pen_.get();
    const settings::Setting& setting = settingOn(row);
    const float top = topOf(row);
    const float y = top + (kRowHeight - kLetter) / 2;
    if (row == chosen_) {
        fill(pen, {0, top, kWidth, kRowHeight}, kChosenBackground);
    }
    const bool usable = setting.canBeChanged(values_);
    drawText(pen, kMargin, y, setting.name, usable ? kText : kGreyedOutText);

    const int place = choiceOf(setting, values_);
    const std::string label =
        settings::labelOf(setting.choices[static_cast<std::size_t>(place)], values_);
    const bool changed = setting.read(values_) != setting.read(saved_);
    const float middle = (kValueX + kNextArrowX + kLetter) / 2;

    const float labelX = middle - static_cast<float>(label.size()) * kLetter / 2;
    if (!usable) {
        drawText(pen, labelX, y, label, kGreyedOutText);
        return;
    }

    if (setting.folder) {
        const float width = static_cast<float>(label.size() + 4) * kLetter;
        fill(pen, {middle - width / 2, top + 1, width, kRowHeight - 2}, kTitleBackground);
        drawText(pen, labelX, y, label, kTitleText);
        return;
    }

    drawText(pen, kValueX, y, "<", kQuietText);
    drawText(pen, labelX, y, label, changed ? kChangedText : kText);
    drawText(pen, kNextArrowX, y, ">", kQuietText);
    const std::optional<settings::Control> button =
        setting.button ? setting.button(values_) : std::nullopt;
    if (button) {
        const float iconX = labelX + static_cast<float>(label.size() + 1) * kLetter;
        fill(pen, {iconX, top, kIconWidth, kRowHeight}, kIconBackground);
        drawIcon(*button, {iconX, top + 0.5f, kIconWidth, kRowHeight - 1});
    }
}

void SettingsMenu::drawWrapped(const std::string& text, float y) {
    constexpr auto kLettersOnALine = static_cast<std::size_t>((kWidth - 2 * kMargin) / kLetter);
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t end = text.size();
        if (end - start > kLettersOnALine) {
            end = text.rfind(' ', start + kLettersOnALine);

            if (end == std::string::npos || end <= start) {
                end = start + kLettersOnALine; // A word longer than the line.
            }
        }

        drawText(pen_.get(), kMargin, y, text.substr(start, end - start), kText);
        y += kLineHeight;
        start = end;
        while (start < text.size() && text[start] == ' ') {
            ++start;
        }
    }
}

} // namespace game_window
