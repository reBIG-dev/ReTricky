#include "launcher_screens.h"

#include "launcher_input.h"
#include "setting_previews.h"

#include "retricky/input/input_names.h"
#include "retricky/input/open_folder.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>

#include <algorithm>
#include <string>
#include <utility>

namespace retricky::launcher {

namespace {

// How long a notice that something went well stays, in milliseconds.
constexpr std::uint64_t kNoticeTime = 8000;
constexpr const char* kNoController =
    "No controller found. Connect one, then press the button you want.";

} // namespace

LauncherScreens::LauncherScreens(std::filesystem::path settingsPath, input::ButtonIcons& icons,
                                 std::string quote, Actions actions)
    : settingsPath_(std::move(settingsPath)), presets_(settingsPath_), icons_(icons),
      actions_(std::move(actions)), community_(actions_.community),
      mods_(settingsPath_.parent_path()), quote_(std::move(quote)) {
    values_ = settings::readGameSettings(settingsPath_).settings;
    saved_ = values_;
    lookForFiles();
    fillControls();
    fillPresets();
}

void LauncherScreens::lookForFiles() {
    settings_ = settings::describeSettings(settings::findPlayersFiles(settingsPath_.parent_path()));
    fillRows();
    mods_.refresh(values_);
    if (model_) {
        model_.DirtyVariable("rows");
        showMods();
    }
}

bool LauncherScreens::isCell(const std::string& name) {
    return name.rfind("key", 0) == 0 || name.rfind("pad", 0) == 0;
}

settings::Control LauncherScreens::controlOf(const std::string& cell) const {
    const std::size_t row = std::stoul(cell.substr(3));
    return settings::shownControls(values_.controllerProfile).at(row).control;
}

settings::Bindings& LauncherScreens::bindingsOf(const std::string& cell) {
    return cell.rfind("key", 0) == 0 ? values_.keyboard : values_.controller();
}

std::string LauncherScreens::iconOf(settings::Control control) {
    const std::string& profile = values_.controllerProfile;
    const std::string name = icons_.nameFor(profile, control);
    return icons_.picture(profile, name) != nullptr ? "icon:" + profile + "/" + name : "";
}

void LauncherScreens::fillControls() {
    const std::string& profile = values_.controllerProfile;
    profile_ = settings::profileLabel(profile);
    controls_.clear();
    for (const settings::ShownControl& control : settings::shownControls(profile)) {
        ControlRow row;
        row.name = control.name;
        row.icon = iconOf(control.control);
        row.button = input::buttonLabel(profile, values_.controller()[control.control]);
        row.key = input::inputLabel(settings::Device::kKeyboard, values_.keyboard[control.control]);
        controls_.push_back(row);
    }
}

void LauncherScreens::fillPresets() {
    presetRows_.clear();
    for (int preset = 0; preset < settings::kPresetCount; ++preset) {
        presetRows_.push_back({settings::presetName(preset), presets_.stateOf(preset, values_),
                               !presets_[preset], preset == replacing_, preset == deleting_});
    }
}

void LauncherScreens::setSiteLinks(std::vector<SiteLink> links) {
    siteLinks_ = std::move(links);
}

void LauncherScreens::setWhatsNew(WhatsNew news) {
    whatsNew_ = std::move(news);
    newsChanged_ = true;

    // The part or button chosen with keys may be gone.
    if (focus_.rfind("news", 0) == 0 || focus_ == "full-notes") {
        focus_ = "play";
    }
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
        row.RegisterMember("greyed_out", &Row::greyedOut);
        row.RegisterMember("heading", &Row::heading);
        row.RegisterMember("icon", &Row::icon);
        row.RegisterMember("is_button", &Row::isButton);
    }
    constructor.RegisterArray<std::vector<Row>>();

    if (Rml::StructHandle<ControlRow> control = constructor.RegisterStruct<ControlRow>()) {
        control.RegisterMember("name", &ControlRow::name);
        control.RegisterMember("icon", &ControlRow::icon);
        control.RegisterMember("key", &ControlRow::key);
        control.RegisterMember("button", &ControlRow::button);
    }
    constructor.RegisterArray<std::vector<ControlRow>>();

    if (Rml::StructHandle<PresetRow> preset = constructor.RegisterStruct<PresetRow>()) {
        preset.RegisterMember("name", &PresetRow::name);
        preset.RegisterMember("state", &PresetRow::state);
        preset.RegisterMember("empty", &PresetRow::empty);
        preset.RegisterMember("replacing", &PresetRow::replacing);
        preset.RegisterMember("deleting", &PresetRow::deleting);
    }
    constructor.RegisterArray<std::vector<PresetRow>>();

    if (Rml::StructHandle<SiteLink> link = constructor.RegisterStruct<SiteLink>()) {
        link.RegisterMember("name", &SiteLink::name);
        link.RegisterMember("icon", &SiteLink::icon);
        link.RegisterMember("logo_only", &SiteLink::logoOnly);
    }
    constructor.RegisterArray<std::vector<SiteLink>>();

    if (Rml::StructHandle<Notice> notice = constructor.RegisterStruct<Notice>()) {
        notice.RegisterMember("text", &Notice::text);
        notice.RegisterMember("icon", &Notice::icon);
    }
    constructor.RegisterArray<std::vector<Notice>>();
    constructor.RegisterArray<std::vector<std::string>>();

    if (auto point = constructor.RegisterStruct<WhatsNew::Point>()) {
        point.RegisterMember("mark", &WhatsNew::Point::mark);
        point.RegisterMember("text", &WhatsNew::Point::text);
    }
    constructor.RegisterArray<std::vector<WhatsNew::Point>>();

    if (auto section = constructor.RegisterStruct<WhatsNew::Section>()) {
        section.RegisterMember("heading", &WhatsNew::Section::heading);
        section.RegisterMember("points", &WhatsNew::Section::points);
    }
    constructor.RegisterArray<std::vector<WhatsNew::Section>>();

    community_.bind(constructor);
    bindMods(constructor);
    constructor.Bind("page", &page_);
    constructor.Bind("tab", &tab_);
    constructor.Bind("rows", &rows_);
    constructor.Bind("controls", &controls_);
    constructor.Bind("presets", &presetRows_);
    constructor.Bind("profile", &profile_);
    constructor.Bind("waiting", &waitingCell_);
    constructor.Bind("seconds_left", &secondsLeft_);
    constructor.Bind("note", &note_);
    constructor.Bind("preview", &preview_);
    constructor.Bind("preview_caption", &previewCaption_);
    constructor.Bind("notices", &notices_);
    constructor.Bind("quote", &quote_);
    constructor.Bind("play_label", &playLabel_);
    constructor.Bind("game_ready", &installation_.ready);
    constructor.Bind("disk_working", &installation_.working);
    constructor.Bind("disk_percent", &installation_.percent);
    constructor.Bind("disk_message", &installation_.message);
    constructor.Bind("disk_button", &installation_.button);
    constructor.Bind("update_text", &updateText_);
    constructor.Bind("update_button", &updateButton_);
    constructor.Bind("links", &siteLinks_);
    constructor.Bind("news_title", &whatsNew_.title);
    constructor.Bind("news_date", &whatsNew_.date);
    constructor.Bind("news_sections", &whatsNew_.sections);
    constructor.Bind("news_address", &whatsNew_.notesAddress);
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

    // A slider was moved: the row, and the slider's new place. A slider also
    // says so when update() puts it in place for another row, which is not the
    // player's doing.
    constructor.BindEventCallback(
        "slide", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& values) {
            if (!values.empty() && !updating_) {
                const auto place = event.GetParameter<float>("value", 0.0f);
                choose(values[0].Get<int>(), static_cast<int>(place + 0.5f));
            }
        });

    constructor.BindEventCallback(
        "point_at", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& values) {
            pointAt(values.empty() ? -1 : values[0].Get<int>());
        });

    constructor.BindEventCallback(
        "press_row", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& values) {
            if (!values.empty()) {
                pressRow(values[0].Get<int>());
            }
        });

    constructor.BindEventCallback("reset", [this](Rml::DataModelHandle, Rml::Event&,
                                                  const Rml::VariantList&) { useDefaults(); });

    // On the Controls tab: another controller profile.
    constructor.BindEventCallback("change_profile", [this](Rml::DataModelHandle, Rml::Event&,
                                                           const Rml::VariantList& values) {
        if (!values.empty()) {
            changeProfile(values[0].Get<int>());
        }
    });

    // On the Controls tab: a cell such as "key3" to change or to empty.
    constructor.BindEventCallback(
        "rebind", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& values) {
            if (!values.empty()) {
                startCapture(values[0].Get<std::string>());
            }
        });

    constructor.BindEventCallback(
        "unbind", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& values) {
            event.StopPropagation(); // The cell under it would ask for a new one.
            if (!values.empty()) {
                bind(values[0].Get<std::string>(), "");
            }
        });
    constructor.BindEventCallback(
        "load_preset", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& values) {
            if (!values.empty()) {
                loadPreset(values[0].Get<int>());
            }
        });
    constructor.BindEventCallback(
        "save_preset", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& values) {
            if (!values.empty()) {
                savePreset(values[0].Get<int>());
            }
        });
    constructor.BindEventCallback(
        "delete_preset", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& values) {
            if (!values.empty()) {
                deletePreset(values[0].Get<int>());
            }
        });
    constructor.BindEventCallback(
        "save", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { save(); });
    constructor.BindEventCallback(
        "play", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { play(); });

    constructor.BindEventCallback("choose_disk",
                                  [this](Rml::DataModelHandle, Rml::Event&,
                                         const Rml::VariantList&) { actions_.chooseDisk(); });

    constructor.BindEventCallback("update", [this](Rml::DataModelHandle, Rml::Event&,
                                                   const Rml::VariantList&) { pressUpdate(); });

    constructor.BindEventCallback(
        "open_notes",
        [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { openFullNotes(); });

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

void LauncherScreens::update(Rml::Context& context) {
    hideOldNotices();
    updating_ = true;
    if (tabChanged_) {
        // RmlUi would reuse the last tab's rows for this one's, and a slider
        // then keeps its old place. Take them away first.
        rows_.clear();
        model_.DirtyVariable("rows");
        context.Update();
        fillRows();
        model_.DirtyVariable("rows");

        // Each tab starts at its top, not where the last one was scrolled to.
        if (Rml::ElementDocument* document = context.GetDocument(0)) {
            if (Rml::Element* rows = document->GetElementById("rows")) {
                rows->SetScrollTop(0);
            }
        }

        tabChanged_ = false;
    }

    if (newsChanged_) {
        // As with the rows: RmlUi would look for the lines of the old news in the new.
        std::vector<WhatsNew::Section> sections;
        sections.swap(whatsNew_.sections);
        model_.DirtyVariable("news_sections");
        context.Update();
        sections.swap(whatsNew_.sections);
        model_.DirtyAllVariables();
        newsChanged_ = false;
    }

    if (modTabChanged_) {
        if (Rml::ElementDocument* document = context.GetDocument(0)) {
            if (Rml::Element* rows = document->GetElementById("mod-rows")) {
                rows->SetScrollTop(0);
            }
        }
        modTabChanged_ = false;
    }

    community_.update(context);
    context.Update();
    updating_ = false;
}

void LauncherScreens::setStatus(const std::string& text) {
    status_ = text;
    statusUntil_ = 0;
    fillNotices();
}

void LauncherScreens::showDone(const std::string& text) {
    status_ = text;
    statusUntil_ = SDL_GetTicks() + kNoticeTime;
    fillNotices();
}

void LauncherScreens::showUpToDate() {
    upToDateUntil_ = SDL_GetTicks() + kNoticeTime;
    fillNotices();
}

void LauncherScreens::fillNotices() {
    notices_.clear();
    if (!status_.empty()) {
        notices_.push_back({status_, statusUntil_ != 0 ? "icons/done.png" : "icons/note.png"});
    }
    if (upToDateUntil_ != 0) {
        notices_.push_back({"Game is up to date.", "icons/done.png"});
    }
    model_.DirtyVariable("notices");
}

void LauncherScreens::hideOldNotices() {
    const std::uint64_t now = SDL_GetTicks();
    if (statusUntil_ != 0 && now >= statusUntil_) {
        setStatus("");
    }
    if (upToDateUntil_ != 0 && now >= upToDateUntil_) {
        upToDateUntil_ = 0;
        fillNotices();
    }
}

void LauncherScreens::showPage(const std::string& page) {
    if (page_ == "settings" && page != "settings" && unsaved_) {
        setStatus("Your settings changes are not saved yet.");
    } else if (page == "settings") {
        setStatus("");
    }

    page_ = page;
    note_.clear();
    pointedAt_.clear();
    showPreview();
    stopAsking();
    if (page_ == "mods") {
        mods_.clearHighlights();
        mods_.refresh(values_);
        showMods();
    }

    if (!focus_.empty()) {
        focus_ = firstFocus();
    }

    model_.DirtyAllVariables();
}

void LauncherScreens::showInstallation(const Installation& installation) {
    const std::string label = installation.ready     ? "Start Game"
                              : installation.working ? "Installing"
                              : installation.copied  ? "Install"
                                                     : "Insert Disk";
    if (installation == installation_ && label == playLabel_) {
        return;
    }

    const bool readyChanged = installation.ready != installation_.ready;
    installation_ = installation;
    playLabel_ = label;
    if (readyChanged) {
        fillRows(); // The Misc tab's settings come and go with the game.
    }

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

void LauncherScreens::pressUpdate() {
    if (updateButton_ == "Restart") {
        actions_.restart();
    } else {
        actions_.update();
    }
}

std::vector<const LauncherScreens::Setting*> LauncherScreens::settingsOnTab() const {
    std::vector<const Setting*> shown;
    // Until the game is installed, the Misc tab is only about installing it.
    if (tab_ == "misc" && !installation_.ready) {
        return shown;
    }
    for (const Setting& setting : settings_) {
        if (setting.tab == tab_) {
            shown.push_back(&setting);
        }
    }
    return shown;
}

void LauncherScreens::fillRows() {
    rows_.clear();
    const Setting* previous = nullptr;
    for (const Setting* setting : settingsOnTab()) {
        const std::string value = setting->read(values_);

        const std::optional<settings::Control> button =
            setting->button ? setting->button(values_) : std::nullopt;

        // A value not in the list (typed into the file by hand) is shown as
        // it is.
        Row row{setting->name,
                value,
                setting->slider,
                0,
                static_cast<int>(setting->choices.size()) - 1,
                setting->experimental,
                !setting->canBeChanged(values_),
                settings::startsHeading(*setting, previous) ? setting->heading : "",
                button ? iconOf(*button) : "",
                setting->folder.has_value()};
        previous = setting;

        for (std::size_t i = 0; i < setting->choices.size(); ++i) {
            if (setting->choices[i].value == value) {
                row.value = settings::labelOf(setting->choices[i], values_);
                row.position = static_cast<int>(i);
            }
        }

        rows_.push_back(row);
    }
}

void LauncherScreens::chooseTab(const std::string& tab) {
    tab_ = tab;
    tabChanged_ = true;
    note_.clear();
    pointedAt_.clear();
    showPreview();
    lookForFiles();
    fillControls(); // The disk may have been imported since: it has the icons.
    replacing_ = -1;
    deleting_ = -1;
    fillPresets();
    model_.DirtyAllVariables();
}

void LauncherScreens::showChanges() {
    unsaved_ = !(values_ == saved_);
    fillRows();
    showPreview();
    fillControls();
    replacing_ = -1;
    deleting_ = -1;
    fillPresets();
    model_.DirtyVariable("rows");
    model_.DirtyVariable("presets");
    model_.DirtyVariable("controls");
    model_.DirtyVariable("profile");
    model_.DirtyVariable("unsaved");
}

// The Controls tab's Defaults button is for that tab, and the other tabs' for
// everything else, so neither undoes the work of the other.
void LauncherScreens::useDefaults() {
    settings::GameSettings defaults;
    if (tab_ == "controls") {
        values_.keyboard = defaults.keyboard;
        values_.controller() = settings::Bindings(settings::Device::kController);
        values_.swapMenuBack = defaults.swapMenuBack;
        values_.cameraButton = defaults.cameraButton;
    } else {
        defaults.keyboard = values_.keyboard;
        defaults.controllers = values_.controllers;
        defaults.controllerProfile = values_.controllerProfile;
        defaults.swapMenuBack = values_.swapMenuBack;
        defaults.cameraButton = values_.cameraButton;
        values_ = defaults;
    }

    showChanges();
}

void LauncherScreens::changeProfile(int step) {
    values_.controllerProfile = settings::profileAfter(values_.controllerProfile, step);
    showChanges();
}

void LauncherScreens::loadPreset(int preset) {
    if (preset < 0 || preset >= settings::kPresetCount || !presets_[preset]) {
        return;
    }
    values_ = *presets_[preset];
    showChanges();
    showDone(settings::presetName(preset) + " loaded." +
             (unsaved_ ? " Save or Start Game keeps it." : ""));
}

void LauncherScreens::savePreset(int preset) {
    if (preset < 0 || preset >= settings::kPresetCount) {
        return;
    }
    if (preset != replacing_ && presets_.wouldReplace(preset, values_)) {
        askToReplace(preset);
        return;
    }
    if (presets_.save(preset, values_)) {
        showDone(settings::presetName(preset) + " saved.");
    } else {
        setStatus("Could not save the preset to " + presets_.pathOf(preset).string());
    }
    stopAsking();
}

void LauncherScreens::deletePreset(int preset) {
    if (preset < 0 || preset >= settings::kPresetCount || !presets_[preset]) {
        return;
    }
    if (preset != deleting_) {
        askToDelete(preset);
        return;
    }
    if (presets_.remove(preset)) {
        showDone(settings::presetName(preset) + " deleted.");
    } else {
        setStatus("Could not delete " + presets_.pathOf(preset).string());
    }
    stopAsking();
}

void LauncherScreens::askToReplace(int preset) {
    replacing_ = preset;
    deleting_ = -1;
    showPresets();
}

void LauncherScreens::askToDelete(int preset) {
    deleting_ = preset;
    replacing_ = -1;
    showPresets();
}

void LauncherScreens::stopAsking() {
    replacing_ = -1;
    deleting_ = -1;
    showPresets();
}

void LauncherScreens::showPresets() {
    fillPresets();
    model_.DirtyVariable("presets");
}

void LauncherScreens::gameClosed() {
    presets_.readAgain();
    saved_ = settings::readGameSettings(settingsPath_).settings;
    if (!unsaved_) {
        values_ = saved_;
    }
    lookForFiles(); // The game noted which title screen had its turn.
    showChanges();
}

void LauncherScreens::showWaiting(const std::string& cell) {
    waitingCell_ = cell;
    secondsLeft_ = capture_.secondsLeft();
    model_.DirtyVariable("waiting");
    model_.DirtyVariable("seconds_left");
}

void LauncherScreens::startCapture(const std::string& cell) {
    const bool wantsKey = cell.rfind("key", 0) == 0;
    const bool haveController = openControllers();
    capture_.start(wantsKey ? settings::Device::kKeyboard : settings::Device::kController);
    setStatus(wantsKey || haveController ? "" : kNoController);
    showWaiting(cell);
}

void LauncherScreens::bind(const std::string& cell, const std::string& inputName) {
    bindingsOf(cell).swapIn(controlOf(cell), inputName);
    setStatus("");
    showChanges();
}

bool LauncherScreens::captureEvent(const SDL_Event& event) {
    using Answer = input::BindingCapture::Answer;
    const Answer answer = capture_.handle(event);
    if (answer == Answer::kReserved) {
        setStatus("ReTricky needs that key itself: press another one.");
    } else if (answer == Answer::kChosen) {
        bind(waitingCell_, capture_.input());
    }
    if (answer != Answer::kNotMine && !capture_.waiting()) {
        showWaiting("");
    }
    return answer != Answer::kNotMine && answer != Answer::kClickedAway;
}

void LauncherScreens::updateCapture() {
    if (capture_.gaveUp()) {
        showWaiting("");
        if (status_ != kNoController) {
            setStatus("Nothing was pressed, so nothing has changed.");
        }
    } else if (capture_.waiting() && capture_.secondsLeft() != secondsLeft_) {
        showWaiting(waitingCell_);
    }
}

void LauncherScreens::save() {
    if (settings::writeGameSettings(values_, settingsPath_)) {
        saved_ = values_;
        showDone("Settings saved.");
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

void LauncherScreens::pressRow(int rowIndex) {
    const std::vector<const Setting*> shown = settingsOnTab();
    if (rowIndex < 0 || rowIndex >= static_cast<int>(shown.size())) {
        return;
    }
    const Setting& setting = *shown[static_cast<std::size_t>(rowIndex)];
    if (setting.folder) {
        setStatus(
            input::openFolder(settings::folderPath(*setting.folder, settingsPath_.parent_path())));
    } else {
        change(rowIndex, 1);
    }
}

void LauncherScreens::choose(int rowIndex, int choiceIndex) {
    const std::vector<const Setting*> shown = settingsOnTab();
    if (rowIndex < 0 || rowIndex >= static_cast<int>(shown.size())) {
        return;
    }
    const Setting& setting = *shown[static_cast<std::size_t>(rowIndex)];
    if (choiceIndex < 0 || choiceIndex >= static_cast<int>(setting.choices.size()) ||
        !setting.canBeChanged(values_)) {
        return;
    }

    // A row can say so of the value it already shows. That is not a choice of the player's:
    // a title picture that is shown because it is the only one stays not chosen.
    const std::string& value = setting.choices[static_cast<std::size_t>(choiceIndex)].value;
    if (setting.read(values_) == value) {
        return;
    }
    setting.write(values_, value);
    showChanges();
}

void LauncherScreens::play() {
    if (!installation_.ready) {
        // No game yet: go to where it is installed from the disk.
        if (!focus_.empty()) {
            focus_ = "disk";
        }

        page_ = "settings";
        chooseTab("misc");
        return;
    }

    // Play with what is on the screen.
    if (unsaved_) {
        save();
    }

    const std::string problem = actions_.play();
    setStatus(problem.empty() ? "Starting the game..." : problem);
}

// From the What's New box. Without an address it has no button for this.
void LauncherScreens::openFullNotes() {
    actions_.openAddress(whatsNew_.notesAddress);
}

void LauncherScreens::pointAt(int rowIndex) {
    const std::vector<const Setting*> shown = settingsOnTab();
    if (rowIndex < 0 || rowIndex >= static_cast<int>(shown.size())) {
        return;
    }

    const Setting& setting = *shown[static_cast<std::size_t>(rowIndex)];
    if (note_ != setting.note) {
        note_ = setting.note;
        model_.DirtyVariable("note");
    }

    if (pointedAt_ != setting.name) {
        pointedAt_ = setting.name;
        showPreview();
    }
}

void LauncherScreens::showPreview() {
    preview_.clear();
    previewCaption_.clear();
    for (const Setting* setting : settingsOnTab()) {
        if (setting->name != pointedAt_ || !setting->canBeChanged(values_)) {
            continue;
        }

        const std::string choice = setting->read(values_);
        if (setting->name == "Title Screen Artwork" && choice != settings::kTitleArtworkOff &&
            choice != settings::kTitleArtworkReTricky &&
            choice != settings::kTitleArtworkInRotation) {
            preview_ = "title:" + choice; // One of the player's own pictures.
            previewCaption_ = choice.substr(choice.rfind('/') + 1);
        } else if (const SettingPreview* preview = previewFor(setting->name, choice)) {
            preview_ = "previews/" + std::string(preview->picture);
            previewCaption_ = preview->caption;
        }
    }

    model_.DirtyVariable("preview");
    model_.DirtyVariable("preview_caption");
}

std::vector<std::vector<std::string>> LauncherScreens::focusLines() const {
    std::vector<std::vector<std::string>> lines;
    std::vector<std::string> topBar = {"home", "community", "mods", "settings"};
    for (std::size_t i = 0; i < siteLinks_.size(); ++i) {
        topBar.push_back("link" + std::to_string(i));
    }

    lines.push_back(topBar);
    if (page_ == "home") {
        if (!whatsNew_.title.empty()) {
            for (std::size_t i = 0; i < whatsNew_.sections.size(); ++i) {
                lines.push_back({"news" + std::to_string(i)}); // To scroll through them.
            }
            if (!whatsNew_.notesAddress.empty()) {
                lines.push_back({"full-notes"});
            }
        }
        lines.push_back({"play", "quit"});
        if (!updateButton_.empty()) {
            lines.back().push_back("update");
        }

        return lines;
    }

    if (page_ == "community") {
        for (std::vector<std::string>& line : community_.focusLines()) {
            lines.push_back(std::move(line));
        }
        return lines;
    }

    if (page_ == "mods") {
        for (std::vector<std::string>& line : focusLinesOfMods()) {
            lines.push_back(std::move(line));
        }
        return lines;
    }

    lines.push_back({"tabs"});
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        lines.push_back({"row" + std::to_string(i)});
    }

    if (tab_ == "controls") {
        lines.push_back({"profile"});
        for (std::size_t i = 0; i < controls_.size(); ++i) {
            lines.push_back({"pad" + std::to_string(i), "key" + std::to_string(i)});
        }
    }

    if (tab_ == "misc" && !installation_.working) {
        lines.push_back({"disk"});
    }
    if (tab_ == "presets") {
        for (std::size_t i = 0; i < presetRows_.size(); ++i) {
            lines.push_back({"load" + std::to_string(i), "store" + std::to_string(i),
                             "delete" + std::to_string(i)});
        }
        lines.push_back({"save", "play"});
    } else {
        lines.push_back({"defaults", "save", "play"});
    }

    return lines;
}

std::string LauncherScreens::firstFocus() const {
    if (page_ == "home") {
        return "play";
    }
    if (page_ == "community") {
        return community_.firstFocus();
    }
    return page_ == "mods" ? "mod-tabs" : "tabs";
}

void LauncherScreens::setFocus(const std::string& name) {
    if (name != focus_) {
        stopAsking();
    }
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

    // Closes what is open, also when it was opened with the mouse.
    if (move == Move::kBack && page_ == "community" && community_.goBack()) {
        setFocus(firstFocus());
        return;
    }

    // The first key only shows which button is chosen.
    if (line < 0) {
        setFocus(firstFocus());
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

    std::vector<std::string> tabs;
    for (const settings::Tab& tab : settings::kTabs) {
        tabs.emplace_back(tab.name);
    }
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
        } else if (focus_ == "mod-tabs") {
            nextModTab(step);
        } else if (onRow) {
            change(std::stoi(focus_.substr(3)), step);
        } else if (focus_ == "profile") {
            changeProfile(step);
        } else {
            moveTo(line, place + step);
        }
        break;
    }
    case Move::kAccept:
        pressFocused();
        break;
    case Move::kBack:
        if (page_ == "mods" && mods_.isHighlighting()) {
            mods_.clearHighlights();
            showMods();
        } else if (page_ != "home") {
            showPage("home");
        }
        break;
    case Move::kClear:
        if (isCell(focus_)) {
            bind(focus_, "");
        }
        break;
    case Move::kPreviousTab:
    case Move::kNextTab:
        if (page_ == "settings") {
            nextTab(move == Move::kPreviousTab ? -1 : 1);
            setFocus("tabs");
        } else if (page_ == "mods") {
            nextModTab(move == Move::kPreviousTab ? -1 : 1);
            setFocus("mod-tabs");
        } else if (page_ == "community") {
            community_.nextTab(move == Move::kPreviousTab ? -1 : 1);
            setFocus(community_.firstFocus());
        }
        break;
    }
}

void LauncherScreens::pressFocused() {
    if (focus_ == "play") {
        play();
    } else if (focus_ == "home") {
        showPage("home");
    } else if (focus_ == "settings" || focus_ == "mods" || focus_ == "community") {
        showPage(focus_);
    } else if (page_ == "community" && community_.press(focus_)) {
        return;
    } else if (focus_ == "full-notes") {
        openFullNotes();
    } else if (focus_ == "update") {
        pressUpdate();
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
        pressRow(std::stoi(focus_.substr(3)));
    } else if (focus_ == "disk") {
        actions_.chooseDisk();
    } else if (focus_ == "profile") {
        changeProfile(1);
    } else if (isCell(focus_)) {
        startCapture(focus_);
    } else if (focus_.rfind("load", 0) == 0) {
        loadPreset(std::stoi(focus_.substr(4)));
    } else if (focus_.rfind("store", 0) == 0) {
        savePreset(std::stoi(focus_.substr(5)));
    } else if (focus_.rfind("delete", 0) == 0) {
        deletePreset(std::stoi(focus_.substr(6)));
    } else if (focus_ == "defaults") {
        useDefaults();
    } else if (focus_ == "save") {
        save();
    } else {
        pressOnMods(focus_);
    }
}

} // namespace retricky::launcher
