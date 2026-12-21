#include "launcher_screens.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>

#include <algorithm>
#include <string>
#include <utility>

namespace retricky::launcher {

LauncherScreens::LauncherScreens(std::filesystem::path settingsPath,
                                 std::vector<std::string> releaseNotes, std::string quote,
                                 Actions actions)
    : settingsPath_(std::move(settingsPath)), settings_(describeSettings()),
      actions_(std::move(actions)), quote_(std::move(quote)), notes_(std::move(releaseNotes)) {
    values_ = settings::readGameSettings(settingsPath_).settings;
    saved_ = values_;
    controls_ = describeControls();
    fillRows();
}

std::vector<LauncherScreens::Setting> LauncherScreens::describeSettings() {
    using settings::GameSettings;
    const std::vector<Choice> onOff = {{"on", "On"}, {"off", "Off"}};
    auto onOffSetting = [&onOff](std::string tab, std::string name, std::string note,
                                 bool GameSettings::*field) {
        return Setting{std::move(tab),
                       std::move(name),
                       std::move(note),
                       onOff,
                       [field](const GameSettings& values) {
                           return std::string(values.*field ? "on" : "off");
                       },
                       [field](GameSettings& values, const std::string& value) {
                           values.*field = value == "on";
                       }};
    };

    // A slider from lowest to highest in steps, shown as percent.
    auto percentSetting = [](std::string tab, std::string name, std::string note, int lowest,
                             int highest, int step, int GameSettings::*field) {
        std::vector<Choice> choices;
        for (int value = lowest; value <= highest; value += step) {
            choices.push_back({std::to_string(value), std::to_string(value) + "%"});
        }
        Setting setting{
            std::move(tab),
            std::move(name),
            std::move(note),
            std::move(choices),
            [field](const GameSettings& values) { return std::to_string(values.*field); },
            [field](GameSettings& values, const std::string& value) {
                values.*field = std::stoi(value);
            }};
        setting.slider = true;
        return setting;
    };

    std::vector<Setting> list;
    list.push_back(
        Setting{"display",
                "Display mode",
                "Windowed: the game in a window you can move and resize. Borderless: the whole "
                "screen, without a border, and other windows are a click away.",
                {{"windowed", "Windowed"}, {"borderless", "Borderless"}},
                [](const GameSettings& values) { return values.windowMode; },
                [](GameSettings& values, const std::string& value) { values.windowMode = value; }});
    list.push_back(percentSetting(
        "display", "Render scale",
        "How sharp the picture is. 100% fits the window; higher draws it larger and shrinks it "
        "for smoother edges, which asks more of your graphics card.",
        settings::kLowestRenderScale, settings::kHighestRenderScale, 25,
        &GameSettings::renderScale));
    list.push_back(percentSetting("display", "Field of view",
                                  "How wide the camera sees, compared with the game's own "
                                  "(100%). Higher shows more around you.",
                                  settings::kLowestFieldOfView, settings::kHighestFieldOfView, 5,
                                  &GameSettings::fieldOfView));
    list.push_back(Setting{
        "display",
        "Menus",
        "Like a TV: the menus a little larger, with the border round their panels off the "
        "screen, as a TV showed them. Whole: all of the menus, border filled in.",
        {{"tv", "Like a TV"}, {"full", "Whole"}},
        [](const GameSettings& values) { return std::string(values.menusLikeTv ? "tv" : "full"); },
        [](GameSettings& values, const std::string& value) {
            values.menusLikeTv = value == "tv";
        }});
    list.push_back(Setting{
        "display",
        "Draw distance",
        "How far ahead you can see. Original is the Xbox's own; Far sees twice as far and Max "
        "four times, so distant mountains and scenery stay in view.",
        {{"original", "Original"}, {"far", "Far"}, {"max", "Max"}},
        [](const GameSettings& values) { return values.drawDistance; },
        [](GameSettings& values, const std::string& value) { values.drawDistance = value; }});
    list.push_back(Setting{
        "display",
        "Screen shape",
        "The shape of your screen. Wider shapes show more of the mountain at the sides; "
        "the menus stay 4:3 in the middle.",
        {{"4:3", "4:3"}, {"16:9", "16:9"}, {"16:10", "16:10"}, {"21:9", "21:9"}, {"32:9", "32:9"}},
        [](const GameSettings& values) { return values.aspect; },
        [](GameSettings& values, const std::string& value) { values.aspect = value; }});
    list.push_back(
        Setting{"display",
                "Race HUD shape",
                "How far out the race HUD spreads. 4:3 keeps it in the middle as on the Xbox; "
                "Whole screen puts it at the screen's edges.",
                {{"4:3", "4:3"},
                 {"16:9", "16:9"},
                 {"16:10", "16:10"},
                 {"21:9", "21:9"},
                 {"32:9", "32:9"},
                 {"full", "Whole screen"}},
                [](const GameSettings& values) { return values.hudAspect; },
                [](GameSettings& values, const std::string& value) { values.hudAspect = value; }});
    Setting hudSize = percentSetting("display", "Race HUD size",
                                     "The size of the race HUD (times, tricks, the boost bar), "
                                     "compared with the game's own (100%).",
                                     settings::kLowestHudSize, settings::kHighestHudSize, 5,
                                     &GameSettings::hudSize);
    hudSize.experimental = true;
    list.push_back(hudSize);
    list.push_back(onOffSetting("display", "Sun glare",
                                "The bright glare when looking towards the sun.",
                                &GameSettings::sunGlare));
    list.push_back(onOffSetting("display", "Sharper textures",
                                "16x anisotropic filtering: the ground and walls stay sharp into "
                                "the distance. Off is the Xbox's own filtering.",
                                &GameSettings::sharperTextures));
    list.push_back(onOffSetting("display", "Screen edge pieces",
                                "Menu pieces the game parks at the top and bottom edge between "
                                "screens. A TV hid them; On draws them anyway.",
                                &GameSettings::showScreenEdge));
    list.push_back(onOffSetting("game", "Unlock everything",
                                "Every track, rider, outfit and board can be picked. Your save "
                                "is not changed: turn this off and your own unlocks are back.",
                                &GameSettings::unlockEverything));
    return list;
}

std::vector<LauncherScreens::Control> LauncherScreens::describeControls() {
    // The keys are fixed in game/main/game_input.cpp; they go by position on
    // the keyboard, so they are in the same place on any layout.
    return {
        {"Left stick", "Arrow keys", "Left stick"},
        {"A", "Space", "A"},
        {"B", "Escape", "B"},
        {"X", "E", "X"},
        {"Y", "R", "Y"},
        {"White", "Q", "Left shoulder"},
        {"Black", "F", "Right shoulder"},
        {"Left trigger", "Left Shift", "Left trigger"},
        {"Right trigger", "Left Ctrl", "Right trigger"},
        {"Start", "Enter", "Start"},
        {"Back", "Tab", "Back / View"},
    };
}

void LauncherScreens::setSiteLinks(std::vector<SiteLink> links) {
    siteLinks_ = std::move(links);
}

bool LauncherScreens::connect(Rml::Context& context) {
    Rml::DataModelConstructor constructor = context.CreateDataModel("launcher");
    if (!constructor) {
        return false;
    }
    if (Rml::StructHandle<Row> row = constructor.RegisterStruct<Row>()) {
        row.RegisterMember("name", &Row::name);
        row.RegisterMember("value", &Row::value);
        row.RegisterMember("slider", &Row::slider);
        row.RegisterMember("position", &Row::position);
        row.RegisterMember("last", &Row::last);
        row.RegisterMember("experimental", &Row::experimental);
    }
    constructor.RegisterArray<std::vector<Row>>();
    if (Rml::StructHandle<Control> control = constructor.RegisterStruct<Control>()) {
        control.RegisterMember("action", &Control::action);
        control.RegisterMember("keyboard", &Control::keyboard);
        control.RegisterMember("controller", &Control::controller);
    }
    constructor.RegisterArray<std::vector<Control>>();
    if (Rml::StructHandle<SiteLink> link = constructor.RegisterStruct<SiteLink>()) {
        link.RegisterMember("name", &SiteLink::name);
    }
    constructor.RegisterArray<std::vector<SiteLink>>();
    constructor.RegisterArray<std::vector<std::string>>();

    constructor.Bind("page", &page_);
    constructor.Bind("tab", &tab_);
    constructor.Bind("rows", &rows_);
    constructor.Bind("controls", &controls_);
    constructor.Bind("note", &note_);
    constructor.Bind("status", &status_);
    constructor.Bind("quote", &quote_);
    constructor.Bind("notes", &notes_);
    constructor.Bind("play_label", &playLabel_);
    constructor.Bind("disk_working", &diskWorking_);
    constructor.Bind("disk_percent", &diskPercent_);
    constructor.Bind("disk_message", &diskMessage_);
    constructor.Bind("update_text", &updateText_);
    constructor.Bind("update_button", &updateButton_);
    constructor.Bind("links", &siteLinks_);
    constructor.Bind("unsaved", &unsaved_);
    constructor.Bind("focus", &focus_);

    // The screens' clicks. Each gets the values written in the brackets in
    // launcher.rml, such as change(it_index, 1).
    constructor.BindEventCallback(
        "show", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& values) {
            if (!values.empty()) {
                showPage(values[0].Get<std::string>());
            }
        });
    constructor.BindEventCallback(
        "choose_tab", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& values) {
            if (!values.empty()) {
                chooseTab(values[0].Get<std::string>());
            }
        });
    constructor.BindEventCallback(
        "change", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& values) {
            if (values.size() == 2) {
                change(values[0].Get<int>(), values[1].Get<int>());
            }
        });
    // A slider was moved: the row, and the slider's new place.
    constructor.BindEventCallback(
        "slide", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& values) {
            if (!values.empty()) {
                const auto place = event.GetParameter<float>("value", 0.0f);
                choose(values[0].Get<int>(), static_cast<int>(place + 0.5f));
            }
        });
    constructor.BindEventCallback(
        "point_at", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& values) {
            pointAt(values.empty() ? -1 : values[0].Get<int>());
        });
    constructor.BindEventCallback(
        "reset", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
            values_ = settings::GameSettings{};
            showChanges();
        });
    constructor.BindEventCallback(
        "save", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { save(); });
    constructor.BindEventCallback(
        "play", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { play(); });
    constructor.BindEventCallback("choose_disk",
                                  [this](Rml::DataModelHandle, Rml::Event&,
                                         const Rml::VariantList&) { actions_.chooseDisk(); });
    constructor.BindEventCallback(
        "update", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
            if (updateButton_ == "Restart") {
                actions_.restart();
            } else {
                actions_.update();
            }
        });
    constructor.BindEventCallback(
        "open_link", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& values) {
            const int index = values.empty() ? -1 : values[0].Get<int>();
            if (index >= 0 && index < static_cast<int>(siteLinks_.size())) {
                actions_.openAddress(siteLinks_[static_cast<std::size_t>(index)].address);
            }
        });
    constructor.BindEventCallback("quit", [this](Rml::DataModelHandle, Rml::Event&,
                                                 const Rml::VariantList&) { actions_.quit(); });

    model_ = constructor.GetModelHandle();
    return true;
}

void LauncherScreens::setStatus(const std::string& text) {
    if (status_ != text) {
        status_ = text;
        model_.DirtyVariable("status");
    }
}

void LauncherScreens::showPage(const std::string& page) {
    if (page_ == "settings" && page != "settings" && unsaved_) {
        setStatus("Your settings changes are not saved yet: press Save to keep them.");
    } else if (page == "settings") {
        setStatus("");
    }
    page_ = page;
    note_.clear();
    if (!focus_.empty()) {
        focus_ = page_ == "home" ? "play" : "tabs";
    }
    model_.DirtyAllVariables();
}

void LauncherScreens::showDisk(bool imported, bool working, int percent,
                               const std::string& message) {
    const std::string label = imported ? "PLAY GAME" : "INSERT DISK";
    if (imported == diskImported_ && label == playLabel_ && working == diskWorking_ &&
        percent == diskPercent_ && message == diskMessage_) {
        return;
    }
    diskImported_ = imported;
    playLabel_ = label;
    diskWorking_ = working;
    diskPercent_ = percent;
    diskMessage_ = message;
    model_.DirtyAllVariables();
}

void LauncherScreens::showUpdate(const std::string& text, const std::string& button) {
    if (text == updateText_ && button == updateButton_) {
        return;
    }
    updateText_ = text;
    updateButton_ = button;
    model_.DirtyAllVariables();
}

std::vector<const LauncherScreens::Setting*> LauncherScreens::settingsOnTab() const {
    std::vector<const Setting*> shown;
    for (const Setting& setting : settings_) {
        if (setting.tab == tab_) {
            shown.push_back(&setting);
        }
    }
    return shown;
}

void LauncherScreens::fillRows() {
    rows_.clear();
    for (const Setting* setting : settingsOnTab()) {
        const std::string value = setting->read(values_);
        // A value not in the list (typed into the file by hand) is shown as
        // it is.
        Row row{setting->name,
                value,
                setting->slider,
                0,
                static_cast<int>(setting->choices.size()) - 1,
                setting->experimental};
        for (std::size_t i = 0; i < setting->choices.size(); ++i) {
            if (setting->choices[i].value == value) {
                row.value = setting->choices[i].label;
                row.position = static_cast<int>(i);
            }
        }
        rows_.push_back(row);
    }
}

void LauncherScreens::chooseTab(const std::string& tab) {
    tab_ = tab;
    note_.clear();
    fillRows();
    model_.DirtyAllVariables();
}

void LauncherScreens::showChanges() {
    unsaved_ = !(values_ == saved_);
    fillRows();
    model_.DirtyVariable("rows");
    model_.DirtyVariable("unsaved");
}

void LauncherScreens::save() {
    if (settings::writeGameSettings(values_, settingsPath_)) {
        saved_ = values_;
        setStatus("Settings saved.");
    } else {
        setStatus("Could not save the settings to " + settingsPath_.string());
    }
    showChanges();
}

void LauncherScreens::change(int rowIndex, int step) {
    const std::vector<const Setting*> shown = settingsOnTab();
    if (rowIndex < 0 || rowIndex >= static_cast<int>(shown.size())) {
        return;
    }
    const Setting& setting = *shown[static_cast<std::size_t>(rowIndex)];
    const int count = static_cast<int>(setting.choices.size());

    // Step from the current choice. Lists go round; sliders stop at the
    // ends. A value not in the list steps to the first (or last) choice.
    const std::string current = setting.read(values_);
    int index = step > 0 ? -1 : count;
    for (int i = 0; i < count; ++i) {
        if (setting.choices[static_cast<std::size_t>(i)].value == current) {
            index = i;
        }
    }
    if (setting.slider) {
        index = std::clamp(index + step, 0, count - 1);
    } else {
        index = ((index + step) % count + count) % count;
    }
    choose(rowIndex, index);
}

void LauncherScreens::choose(int rowIndex, int choiceIndex) {
    const std::vector<const Setting*> shown = settingsOnTab();
    if (rowIndex < 0 || rowIndex >= static_cast<int>(shown.size())) {
        return;
    }
    const Setting& setting = *shown[static_cast<std::size_t>(rowIndex)];
    if (choiceIndex < 0 || choiceIndex >= static_cast<int>(setting.choices.size())) {
        return;
    }
    setting.write(values_, setting.choices[static_cast<std::size_t>(choiceIndex)].value);
    showChanges();
}

void LauncherScreens::play() {
    if (!diskImported_) {
        // No game yet: go to where the disk is imported.
        if (!focus_.empty()) {
            focus_ = "disk";
        }
        page_ = "settings";
        chooseTab("game");
        return;
    }
    // Play with what is on the screen.
    if (unsaved_) {
        save();
    }
    const std::string problem = actions_.play();
    setStatus(problem.empty() ? "Starting the game..." : problem);
}

void LauncherScreens::pointAt(int rowIndex) {
    const std::vector<const Setting*> shown = settingsOnTab();
    if (rowIndex >= 0 && rowIndex < static_cast<int>(shown.size()) &&
        note_ != shown[static_cast<std::size_t>(rowIndex)]->note) {
        note_ = shown[static_cast<std::size_t>(rowIndex)]->note;
        model_.DirtyVariable("note");
    }
}

std::vector<std::vector<std::string>> LauncherScreens::focusLines() const {
    std::vector<std::vector<std::string>> lines;
    if (page_ == "home") {
        lines = {{"play"}, {"settings"}, {"quit"}};
        std::vector<std::string> links;
        for (std::size_t i = 0; i < siteLinks_.size(); ++i) {
            links.push_back("link" + std::to_string(i));
        }
        if (!links.empty()) {
            lines.push_back(links);
        }
        return lines;
    }
    lines.push_back({"tabs"});
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        lines.push_back({"row" + std::to_string(i)});
    }
    if (tab_ == "game" && !diskWorking_) {
        lines.push_back({"disk"});
    }
    lines.push_back({"back", "defaults", "save", "play"});
    return lines;
}

void LauncherScreens::setFocus(const std::string& name) {
    focus_ = name;
    if (name.rfind("row", 0) == 0) {
        pointAt(std::stoi(name.substr(3)));
    }
    model_.DirtyVariable("focus");
}

void LauncherScreens::mouseMoved() {
    if (!focus_.empty()) {
        focus_.clear();
        model_.DirtyVariable("focus");
    }
}

void LauncherScreens::press(Move move) {
    const std::vector<std::vector<std::string>> lines = focusLines();
    // Where the chosen button is: its line, and its place on the line.
    int line = -1;
    int place = 0;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        for (std::size_t j = 0; j < lines[i].size(); ++j) {
            if (lines[i][j] == focus_) {
                line = static_cast<int>(i);
                place = static_cast<int>(j);
            }
        }
    }
    // The first key only shows which button is chosen.
    if (line < 0) {
        setFocus(page_ == "home" ? "play" : "tabs");
        return;
    }
    const bool onRow = focus_.rfind("row", 0) == 0;
    const auto lineCount = static_cast<int>(lines.size());
    auto moveTo = [&](int newLine, int newPlace) {
        newLine = std::clamp(newLine, 0, lineCount - 1);
        const std::vector<std::string>& target = lines[static_cast<std::size_t>(newLine)];
        newPlace = std::clamp(newPlace, 0, static_cast<int>(target.size()) - 1);
        setFocus(target[static_cast<std::size_t>(newPlace)]);
    };
    const std::vector<std::string> tabs = {"display", "game", "controls"};
    auto nextTab = [&](int step) {
        const auto found = std::find(tabs.begin(), tabs.end(), tab_);
        const int index = found == tabs.end() ? 0 : static_cast<int>(found - tabs.begin());
        const int count = static_cast<int>(tabs.size());
        chooseTab(tabs[static_cast<std::size_t>(((index + step) % count + count) % count)]);
    };

    switch (move) {
    case Move::kUp:
        moveTo(line - 1, place);
        break;
    case Move::kDown:
        moveTo(line + 1, place);
        break;
    case Move::kLeft:
    case Move::kRight: {
        const int step = move == Move::kLeft ? -1 : 1;
        if (focus_ == "tabs") {
            nextTab(step);
        } else if (onRow) {
            change(std::stoi(focus_.substr(3)), step);
        } else {
            moveTo(line, place + step);
        }
        break;
    }
    case Move::kAccept:
        pressFocused();
        break;
    case Move::kBack:
        if (page_ == "settings") {
            showPage("home");
        }
        break;
    case Move::kPreviousTab:
    case Move::kNextTab:
        if (page_ == "settings") {
            nextTab(move == Move::kPreviousTab ? -1 : 1);
            setFocus("tabs");
        }
        break;
    }
}

void LauncherScreens::pressFocused() {
    if (focus_ == "play") {
        play();
    } else if (focus_ == "settings") {
        showPage("settings");
    } else if (focus_ == "quit") {
        actions_.quit();
    } else if (focus_.rfind("link", 0) == 0) {
        const auto index = static_cast<std::size_t>(std::stoi(focus_.substr(4)));
        if (index < siteLinks_.size()) {
            actions_.openAddress(siteLinks_[index].address);
        }
    } else if (focus_ == "tabs") {
        press(Move::kNextTab);
    } else if (focus_.rfind("row", 0) == 0) {
        change(std::stoi(focus_.substr(3)), 1);
    } else if (focus_ == "disk") {
        actions_.chooseDisk();
    } else if (focus_ == "back") {
        showPage("home");
    } else if (focus_ == "defaults") {
        values_ = settings::GameSettings{};
        showChanges();
    } else if (focus_ == "save") {
        save();
    }
}

} // namespace retricky::launcher
