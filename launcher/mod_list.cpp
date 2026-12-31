#include "mod_list.h"

#include "retricky/modding/mod_texts.h"
#include "retricky/settings/camera_presets.h"
#include "retricky/settings/players_files.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <fstream>
#include <map>
#include <string_view>
#include <system_error>
#include <utility>

namespace retricky::launcher {

namespace {

using mod_choices::Folders;
using mod_texts::inSmallLetters;
using settings::kTitleArtworkInRotation;

constexpr const char* kUi = "ui";

struct TabTexts {
    const char* name;
    const char* label;
    const char* note;
    const char* emptyText;
};

// In the order of the tabs.
constexpr std::array kTabs = {
    TabTexts{"maps", "Maps",
             "Map support comes in v2.0. You can add maps and switch them on or off now, but they "
             "will not show in the game until then.",
             "No maps yet. Get one on the Community page, or put it in mods/maps, in a folder of "
             "its own."},
    TabTexts{"skins", "Skins",
             "Texture support for outfits comes in v2.0. You can add them and switch them on or "
             "off now, but they will not show in the game until then.",
             "No outfits yet. Get one on the Community page, or put it in mods/skins, in a folder "
             "of its own."},
    TabTexts{"boards", "Boards",
             "Texture support for boards comes in v2.0. You can add them and switch them on or "
             "off now, but they will not show in the game until then.",
             "No boards yet. Get one on the Community page, or put it in mods/boards, in a folder "
             "of its own."},
    TabTexts{"music", "Music",
             "Music support comes in a later version. You can add music and switch it on or off "
             "now, but it will not play in the game until then.",
             "No music yet. Put it in mods/music, in a folder of its own."},
    TabTexts{
        kUi, "UI",
        "Title screens and camera presets work now. Choose between the camera presets that are "
        "on under Settings, Gameplay. Other UI mods show in the game from v2.0.",
        "No UI mods yet. Get one on the Community page. Your own title screens (PNG pictures) go "
        "in mods/ui/title, and your own camera presets in mods/ui/camera."},
};

const TabTexts& textsOf(const std::string& tab) {
    return *std::ranges::find(kTabs, std::string_view(tab), &TabTexts::name);
}

bool isPng(const std::filesystem::path& path) {
    constexpr std::string_view kStart = "\x89PNG\r\n\x1A\n";
    std::string start(kStart.size(), '\0');
    std::ifstream file(path, std::ios::binary);
    file.read(start.data(), static_cast<std::streamsize>(start.size()));
    return file && start == kStart;
}

// Of a file in a UI mod, such as "my-mod/camera/mine.toml": "my-mod/". "" for any other.
std::string modOf(const std::string& name) {
    return name.substr(0, name.find('/') + 1);
}

std::string fileOf(const std::string& name) {
    return name.substr(name.rfind('/') + 1);
}

// Says where they are of those with the same title.
void tellApart(std::vector<FoundMod>& mods) {
    std::map<std::string, int> count;
    for (const FoundMod& mod : mods) {
        ++count[mod.title];
    }
    for (FoundMod& mod : mods) {
        if (count[mod.title] > 1) {
            mod.details += (mod.details.empty() ? "in " : ", in ") + mod.name;
        }
    }
}

// The name of a file without its .png or .toml.
std::string withoutExtension(const std::string& file) {
    return file.substr(0, file.rfind('.'));
}

} // namespace

ModList::ModList(const std::filesystem::path& userData)
    : userData_(userData), mods_(settings::modsFolder(userData)),
      choices_(mod_choices::choicesFile(userData)) {
    parts_ = {{"maps", "", "map", "maps", ModCategory::kMaps, {}},
              {"skins", "", "outfit", "outfits", ModCategory::kSkins, {}},
              {"boards", "", "board", "boards", ModCategory::kBoards, {}},
              {"music", "", "music mod", "music mods", ModCategory::kMusic, {}},
              {kUi, "Title screens", "title screen", "title screens", ModCategory::kTitles, {}},
              {kUi, "Camera presets", "camera preset", "camera presets", ModCategory::kCameras, {}},
              {kUi, "Other UI mods (from v2.0)", "UI mod", "UI mods", ModCategory::kUi, {}}};
    fill();
}

std::size_t ModList::refresh(const settings::GameSettings& settings) {
    inSettings_ = {settings.titleArtwork, settings.cameraPreset};
    choices_.read(); // The game writes whose turn it was.

    std::size_t count = 0;
    for (Part& part : parts_) {
        part.mods = part.category == ModCategory::kCameras  ? findCameras()
                    : part.category == ModCategory::kTitles ? findTitles()
                    : part.category == ModCategory::kUi     ? findPackages()
                                                            : findMods(mods_, part.category);
        count += part.mods.size();
    }

    std::erase_if(highlighted_, [found = usable(titles())](const std::string& name) {
        return std::ranges::find(found, name) == found.end();
    });
    fill();
    return count;
}

std::vector<FoundMod> ModList::findTitles() const {
    std::vector<FoundMod> found;
    const std::vector<std::string> names = settings::titlePicturesOf(userData_);
    for (const std::string& name : names) {
        const bool isUsable = isPng(settings::titlePictureFile(userData_, name));
        const std::string inMods = modOf(name).empty() ? "ui/title/" + name : "ui/" + name;
        const std::string label = settings::titlePictureLabel(name, names);
        const bool isFile = label == fileOf(name);
        found.push_back({name, isFile ? withoutExtension(label) : label, "", inMods,
                         isUsable ? "" : "It is not a PNG picture."});
    }
    tellApart(found);
    return found;
}

// The folder of a preset can have a picture and a version, or else a folder around that one in the
// same mod. Those straight in mods/ui/camera have no folder of their own.
AboutFolder ModList::aboutPreset(const std::string& name) const {
    std::string folder = name;
    while (folder.find('/') != std::string::npos) {
        folder.resize(folder.rfind('/'));
        if (inSmallLetters(folder) == "camera") {
            break;
        }
        AboutFolder about = aboutFolder(mods_ / kUi / std::u8string(folder.begin(), folder.end()));
        if (!about.picture.empty()) {
            about.picture.insert(0, std::string(kUi) + "/" + folder + "/");
        }
        if (!about.picture.empty() || !about.version.empty()) {
            return about;
        }
    }
    return {};
}

// Also those with a mistake, as whoever writes one wants to know what it is.
std::vector<FoundMod> ModList::findCameras() const {
    std::vector<FoundMod> found;
    for (const std::string& name : settings::cameraPresetFilesOf(userData_)) {
        const settings::CameraPresetResult result =
            settings::readCameraPreset(settings::cameraPresetFile(userData_, name));
        const AboutFolder about = aboutPreset(name);
        if (result.preset) {
            const std::string& author = result.preset->author;
            std::string details = about.version;
            if (!author.empty()) {
                details += (details.empty() ? "by " : " by ") + author;
            }
            found.push_back({name, result.preset->name, details, about.picture, ""});
        } else {
            found.push_back({name, withoutExtension(fileOf(name)), "", about.picture,
                             "It has a mistake: " + result.problem + "."});
        }
    }
    tellApart(found);
    return found;
}

// A mod with only title screens and camera presets is shown as those.
std::vector<FoundMod> ModList::findPackages() const {
    std::vector<FoundMod> found = findMods(mods_, ModCategory::kUi);
    std::erase_if(found, [this](const FoundMod& mod) {
        return !mod.problem.empty() && std::ranges::any_of(parts_, [&mod](const Part& part) {
            return part.tab == kUi && part.category != ModCategory::kUi &&
                   std::ranges::find(part.mods, mod.name + "/", [](const FoundMod& file) {
                       return modOf(file.name);
                   }) != part.mods.end();
        });
    });
    return found;
}

void ModList::chooseTab(const std::string& name) {
    if (std::ranges::find(tabs_, name, &Tab::name) != tabs_.end()) {
        tab_ = name;
        highlighted_.clear();
        fill();
    }
}

void ModList::nextTab(int step) {
    const auto count = static_cast<int>(tabs_.size());
    const auto place = static_cast<int>(std::ranges::find(tabs_, tab_, &Tab::name) - tabs_.begin());
    chooseTab(std::string(tabs_[static_cast<std::size_t>((place + step + count) % count)].name));
}

const ModList::Part& ModList::titles() const {
    return *std::ranges::find(parts_, ModCategory::kTitles, &Part::category);
}

Folders ModList::usable(const Part& part) {
    Folders names;
    for (const FoundMod& mod : part.mods) {
        if (mod.problem.empty()) {
            names.push_back(mod.name);
        }
    }
    return names;
}

std::optional<ModList::Place> ModList::placeOf(int row) const {
    for (const Part& part : parts_) {
        if (part.tab != tab_) {
            continue;
        }
        const auto count = static_cast<int>(part.mods.size());
        if (row >= 0 && row < count) {
            const FoundMod& mod = part.mods[static_cast<std::size_t>(row)];
            return mod.problem.empty() ? std::optional(Place{&part, &mod}) : std::nullopt;
        }
        row -= count;
    }
    return std::nullopt;
}

mod_choices::Rotation ModList::rotation() const {
    return choices_.rotation(ModCategory::kTitles, usable(titles()));
}

bool ModList::canRotate() const {
    return tab_ == kUi && titles().mods.size() >= 2;
}

bool ModList::isRotating() const {
    return tab_ == kUi && inSettings_.titleArtwork == kTitleArtworkInRotation &&
           !rotation().mods.empty();
}

bool ModList::isRandom() const {
    return rotation().isRandom;
}

std::string ModList::titleOn() const {
    return settings::titlePictureFor(inSettings_.titleArtwork, usable(titles())).value_or("");
}

bool ModList::isOn(const Part& part, const FoundMod& mod) const {
    if (!mod.problem.empty()) {
        return false;
    }
    if (part.category != ModCategory::kTitles) {
        return choices_.isOn(part.category, mod.name, usable(part));
    }

    if (isRotating()) {
        const Folders takeTurns = rotation().mods;
        return std::ranges::find(takeTurns, mod.name) != takeTurns.end();
    }
    return titleOn() == mod.name;
}

bool ModList::isInUse(const Part& part, const FoundMod& mod) const {
    return part.category == ModCategory::kCameras && inSettings_.cameraPreset == mod.name &&
           isOn(part, mod);
}

std::ptrdiff_t ModList::countOn(const Part& part) const {
    return std::ranges::count_if(part.mods, [&](const FoundMod& mod) { return isOn(part, mod); });
}

void ModList::toggle(int row) {
    const std::optional<Place> place = placeOf(row);
    if (!place) {
        return;
    }

    const auto& [part, mod] = *place;
    const bool on = !isOn(*part, *mod);
    if (part->category == ModCategory::kTitles) {
        toggleTitle(mod->name);
        return;
    }
    if (part->category == ModCategory::kCameras && !on && inSettings_.cameraPreset == mod->name) {
        inSettings_.cameraPreset = "";
    }
    choices_.setOn(part->category, mod->name, on, usable(*part));
    saveChoices();
}

void ModList::toggleTitle(const std::string& name) {
    mod_choices::Rotation takeTurns = rotation();
    const auto turn = std::ranges::find(takeTurns.mods, name);
    if (!isRotating()) {
        inSettings_.titleArtwork = name == titleOn() ? settings::kTitleArtworkReTricky : name;
    } else if (turn == takeTurns.mods.end()) {
        inSettings_.titleArtwork = name; // Instead of the rotation.
    } else if (takeTurns.mods.size() > 2) {
        takeTurns.mods.erase(turn);
        choices_.setRotation(ModCategory::kTitles, takeTurns.mods, takeTurns.isRandom);
        saveChoices();
    } else {
        // The other one is left, which has nothing to take turns with.
        inSettings_.titleArtwork = takeTurns.mods[turn == takeTurns.mods.begin() ? 1 : 0];
    }
    fill();
}

void ModList::highlight(int row) {
    const std::optional<Place> place = placeOf(row);
    if (!place || place->part->category != ModCategory::kTitles || !canRotate()) {
        return;
    }
    if (highlighted_.empty() && isRotating()) {
        highlighted_ = rotation().mods;
    }
    if (std::erase(highlighted_, place->mod->name) == 0) {
        highlighted_.push_back(place->mod->name);
    }
    fill();
}

void ModList::clearHighlights() {
    highlighted_.clear();
    fill();
}

bool ModList::setRotation() {
    if (highlighted_.size() < 2) {
        return false;
    }
    choices_.setRotation(ModCategory::kTitles, std::exchange(highlighted_, {}), isRandom());
    saveChoices();
    if (isSaved_) {
        inSettings_.titleArtwork = kTitleArtworkInRotation;
        fill();
    }
    return true;
}

void ModList::setRandom(bool isRandom) {
    if (isRotating() && isRandom != this->isRandom()) {
        choices_.setRotation(ModCategory::kTitles, rotation().mods, isRandom);
        saveChoices();
    }
}

void ModList::endRotation() {
    if (isRotating()) {
        const mod_choices::Rotation ended = rotation();
        const auto last = std::ranges::find(ended.mods, ended.last);
        inSettings_.titleArtwork = last != ended.mods.end() ? *last : ended.mods.front();
        fill();
    }
}

void ModList::saveChoices() {
    isSaved_ = choices_.write();
    fill();
}

std::string ModList::titleOf(const std::string& name) const {
    const auto title = std::ranges::find(titles().mods, name, &FoundMod::name);
    return title != titles().mods.end() ? title->title : "";
}

std::string ModList::describeUi() const {
    if (!highlighted_.empty()) {
        const std::string count = std::to_string(highlighted_.size()) + " highlighted";
        return highlighted_.size() < 2 ? count + ". Highlight at least two for a rotation." : count;
    }

    std::string text;
    if (isRotating()) {
        const mod_choices::Rotation takeTurns = rotation();
        text = std::to_string(takeTurns.mods.size()) + " title screens take turns";
        text += takeTurns.isRandom ? " at random" : ". Next: " + titleOf(nextInRotation(takeTurns));
    } else {
        const std::string title = titleOn();
        const bool isOff = inSettings_.titleArtwork == settings::kTitleArtworkOff;
        text = "Title screen: ";
        text += !title.empty() ? titleOf(title) : isOff ? "as on the Xbox" : "ReTricky";
    }

    std::string camera = "SSX Tricky";
    std::ptrdiff_t count = 0;
    for (const Part& part : parts_) {
        if (part.category == ModCategory::kCameras) {
            count = countOn(part);
            const auto used = std::ranges::find_if(
                part.mods, [&](const FoundMod& mod) { return isInUse(part, mod); });
            camera = used != part.mods.end() ? used->title : camera;
        }
    }
    text += ". Cameras: " + camera;
    return count == 0 ? text : text + ", " + std::to_string(count) + " to choose from";
}

std::string ModList::describe() const {
    if (tab_ == kUi) {
        return describeUi();
    }
    const Part& part = *std::ranges::find(parts_, tab_, &Part::tab);
    return std::to_string(countOn(part)) + " of " + std::to_string(part.mods.size()) + " " +
           (part.mods.size() == 1 ? part.one : part.many) + " switched on";
}

void ModList::fill() {
    tabs_.clear();
    for (const TabTexts& tab : kTabs) {
        std::size_t count = 0;
        for (const Part& part : parts_) {
            count += part.tab == tab.name ? part.mods.size() : 0;
        }
        tabs_.push_back({tab.name, std::string(tab.label) + " (" + std::to_string(count) + ")"});
    }

    rows_.clear();
    const mod_choices::Rotation takeTurns = isRotating() ? rotation() : mod_choices::Rotation{};
    const Folders& numbered = isHighlighting() ? highlighted_ : takeTurns.mods;
    for (const Part& part : parts_) {
        if (part.tab != tab_) {
            continue;
        }
        for (const FoundMod& mod : part.mods) {
            Row row;
            row.heading = &mod == part.mods.data() ? part.heading : "";
            row.title = mod.title;
            row.details = mod.problem.empty() ? mod.details : mod.problem;
            row.picture = mod.picture;
            row.on = isOn(part, mod);
            row.broken = !mod.problem.empty();
            row.canTurn = part.category == ModCategory::kTitles && canRotate();
            row.turn = isInUse(part, mod) ? "In use" : "";

            const auto turn = std::ranges::find(numbered, mod.name);
            if (row.canTurn && turn != numbered.end()) {
                row.highlighted = isHighlighting();
                row.turn = takeTurns.isRandom && !isHighlighting()
                               ? "Random"
                               : std::to_string(turn - numbered.begin() + 1);
            }
            rows_.push_back(std::move(row));
        }
    }

    const TabTexts& texts = textsOf(tab_);
    note_ = texts.note;
    emptyText_ = rows_.empty() ? texts.emptyText : "";
    summary_ = rows_.empty() ? "" : describe();
}

} // namespace retricky::launcher
