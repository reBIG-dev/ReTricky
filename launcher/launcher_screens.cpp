#include "launcher_screens.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <utility>

namespace retricky::launcher {

LauncherScreens::LauncherScreens(std::filesystem::path settingsPath,
                                 std::vector<std::string> releaseNotes, std::string quote,
                                 Actions actions)
    : settingsPath_(std::move(settingsPath)), settings_(describeSettings()),
      actions_(std::move(actions)), quote_(std::move(quote)), notes_(std::move(releaseNotes)) {
    values_ = settings::readGameSettings(settingsPath_).settings;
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

    std::vector<Setting> list;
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

bool LauncherScreens::connect(Rml::Context& context) {
    Rml::DataModelConstructor constructor = context.CreateDataModel("launcher");
    if (!constructor) {
        return false;
    }
    if (Rml::StructHandle<Row> row = constructor.RegisterStruct<Row>()) {
        row.RegisterMember("name", &Row::name);
        row.RegisterMember("value", &Row::value);
    }
    constructor.RegisterArray<std::vector<Row>>();
    constructor.RegisterArray<std::vector<std::string>>();

    constructor.Bind("page", &page_);
    constructor.Bind("tab", &tab_);
    constructor.Bind("rows", &rows_);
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
                tab_ = values[0].Get<std::string>();
                note_.clear();
                fillRows();
                model_.DirtyAllVariables();
            }
        });
    constructor.BindEventCallback(
        "change", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& values) {
            if (values.size() == 2) {
                change(values[0].Get<int>(), values[1].Get<int>());
            }
        });
    constructor.BindEventCallback(
        "point_at", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& values) {
            const std::vector<const Setting*> shown = settingsOnTab();
            const int index = values.empty() ? -1 : values[0].Get<int>();
            if (index >= 0 && index < static_cast<int>(shown.size()) &&
                note_ != shown[static_cast<std::size_t>(index)]->note) {
                note_ = shown[static_cast<std::size_t>(index)]->note;
                model_.DirtyVariable("note");
            }
        });
    constructor.BindEventCallback(
        "reset", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
            values_ = settings::GameSettings{};
            save();
            fillRows();
            model_.DirtyVariable("rows");
        });
    constructor.BindEventCallback(
        "play", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
            if (!diskImported_) {
                // No game yet: go to where the disk is imported.
                tab_ = "disk";
                fillRows();
                showPage("settings");
                return;
            }
            const std::string problem = actions_.play();
            setStatus(problem.empty() ? "Starting the game..." : problem);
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
    page_ = page;
    note_.clear();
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
        std::string label = value;
        for (const Choice& choice : setting->choices) {
            if (choice.value == value) {
                label = choice.label;
            }
        }
        rows_.push_back(Row{setting->name, label});
    }
}

void LauncherScreens::change(int rowIndex, int step) {
    const std::vector<const Setting*> shown = settingsOnTab();
    if (rowIndex < 0 || rowIndex >= static_cast<int>(shown.size())) {
        return;
    }
    const Setting& setting = *shown[static_cast<std::size_t>(rowIndex)];
    const int count = static_cast<int>(setting.choices.size());

    // Step from the current choice, round the list. A value not in the list
    // steps to the first (or last) choice.
    const std::string current = setting.read(values_);
    int index = step > 0 ? -1 : count;
    for (int i = 0; i < count; ++i) {
        if (setting.choices[static_cast<std::size_t>(i)].value == current) {
            index = i;
        }
    }
    index = ((index + step) % count + count) % count;
    setting.write(values_, setting.choices[static_cast<std::size_t>(index)].value);

    save();
    fillRows();
    model_.DirtyVariable("rows");
}

void LauncherScreens::save() {
    if (!settings::writeGameSettings(values_, settingsPath_)) {
        setStatus("Could not save the settings to " + settingsPath_.string());
    }
}

} // namespace retricky::launcher
