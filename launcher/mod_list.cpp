#include "mod_list.h"

#include "retricky/modding/custom_map_packages.h"
#include "retricky/modding/custom_texture_packages.h"
#include "retricky/modding/mod_texts.h"
#include "retricky/settings/players_files.h"

#include <algorithm>
#include <utility>

namespace retricky::launcher {

namespace {

// Such as "v1.2 by TeamTricky", or the folder's name if the mod says neither.
std::string detailsOf(std::string version, const std::string& author, const std::string& folder) {
    if (!version.empty() && version.front() >= '0' && version.front() <= '9') {
        version.insert(0, "v");
    }
    const std::string maker = author.empty() || author == "Unknown" ? "" : "by " + author;
    if (version.empty() && maker.empty()) {
        return folder;
    }
    return mod_texts::toUtf8(version + (version.empty() || maker.empty() ? "" : " ") + maker);
}

} // namespace

ModList::ModList(const std::filesystem::path& userData)
    : mods_(settings::modsFolder(userData)), choices_(mod_choices::choicesFile(userData)) {
    categories_ = {{"maps", "Maps", "map", "maps", ModCategory::kMaps, {}},
                   {"skins", "Skins", "skin", "skins", ModCategory::kSkins, {}},
                   {"boards", "Boards", "board", "boards", ModCategory::kBoards, {}},
                   {"packs", "Packs", "pack", "packs", ModCategory::kPacks, {}},
                   {"music", "Soundtracks", "soundtrack", "soundtracks", std::nullopt, {}},
                   {"ui", "UI", "UI mod", "UI mods", ModCategory::kUi, {}}};
    refresh();
}

std::size_t ModList::refresh() {
    choices_.read(); // The game writes whose turn it was.
    for (Category& category : categories_) {
        category.mods.clear();
    }

    for (const custom_map_packages::Map& map : custom_map_packages::findMaps(mods_ / "maps")) {
        categories_.front().mods.push_back({map.folder, mod_texts::toUtf8(map.title),
                                            detailsOf(map.version, map.author, map.folder)});
    }

    std::vector<custom_texture_packages::Package> packages =
        custom_texture_packages::findPackages(mods_);
    std::ranges::stable_sort(packages, {}, [](const custom_texture_packages::Package& package) {
        return mod_texts::inSmallLetters(package.title);
    });
    for (const custom_texture_packages::Package& package : packages) {
        const auto category = std::ranges::find(categories_, package.category, &Category::category);
        category->mods.push_back({package.folder, mod_texts::toUtf8(package.title),
                                  detailsOf(package.version, package.author, package.folder)});
    }

    std::size_t count = 0;
    for (const Category& category : categories_) {
        count += category.mods.size();
    }
    std::erase_if(highlighted_, [found = foldersOf(chosen())](const std::string& folder) {
        return std::ranges::find(found, folder) == found.end();
    });
    fill();
    return count;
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

ModList::Category& ModList::chosen() {
    return *std::ranges::find(categories_, tab_, &Category::name);
}

const ModList::Mod* ModList::modAt(int row) {
    const Category& category = chosen();
    const bool isThere = category.category && row >= 0 && std::cmp_less(row, category.mods.size());
    return isThere ? &category.mods[static_cast<std::size_t>(row)] : nullptr;
}

mod_choices::Folders ModList::foldersOf(const Category& category) const {
    mod_choices::Folders folders;
    for (const Mod& mod : category.mods) {
        folders.push_back(mod.folder);
    }
    return folders;
}

void ModList::toggle(int row) {
    if (const Mod* mod = modAt(row)) {
        const mod_choices::Folders found = foldersOf(chosen());
        const ModCategory category = *chosen().category;
        choices_.setOn(category, mod->folder, !choices_.isOn(category, mod->folder, found), found);
        save();
    }
}

void ModList::highlight(int row) {
    const Mod* mod = modAt(row);
    if (mod == nullptr) {
        return;
    }
    if (highlighted_.empty()) {
        highlighted_ = choices_.rotation(*chosen().category, foldersOf(chosen())).mods;
    }
    if (std::erase(highlighted_, mod->folder) == 0) {
        highlighted_.push_back(mod->folder);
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
    choices_.setRotation(*chosen().category, std::exchange(highlighted_, {}), isRandom_);
    save();
    return true;
}

void ModList::setRandom(bool isRandom) {
    if (isRotating_ && isRandom != isRandom_) {
        const ModCategory category = *chosen().category;
        const mod_choices::Folders mods = choices_.rotation(category, foldersOf(chosen())).mods;
        choices_.setRotation(category, mods, isRandom);
        save();
    }
}

void ModList::endRotation() {
    if (isRotating_) {
        choices_.endRotation(*chosen().category);
        save();
    }
}

void ModList::save() {
    isSaved_ = choices_.write();
    fill();
}

std::string ModList::describe(const Category& category, std::size_t on,
                              const mod_choices::Rotation& rotation) const {
    if (!highlighted_.empty()) {
        const std::string count = std::to_string(highlighted_.size()) + " highlighted";
        return highlighted_.size() < 2 ? count + ". Highlight at least two for a rotation." : count;
    }

    const std::string all = std::to_string(category.mods.size()) + " " +
                            (category.mods.size() == 1 ? category.one : category.many);
    const std::string active = std::to_string(on) + " of " + all + " active";
    if (rotation.mods.empty()) {
        return active;
    }

    const std::string turns = std::to_string(rotation.mods.size());
    const bool isOfTheRiders =
        category.category != ModCategory::kMaps && category.category != ModCategory::kUi;
    if (isOfTheRiders) {
        return active + ", " + turns + " taking turns on the riders";
    }

    std::string text = mod_choices::onlyOneIsOn(*category.category)
                           ? turns + " of " + all + " taking turns"
                           : active + ", " + turns + " taking turns";
    if (!rotation.isRandom) {
        const std::string next = nextInRotation(rotation);
        text += ". Next: " + std::ranges::find(category.mods, next, &Mod::folder)->title;
    }
    return text;
}

void ModList::fill() {
    tabs_.clear();
    for (const Category& category : categories_) {
        const std::string count = " (" + std::to_string(category.mods.size()) + ")";
        // Packs are rare: their tab is only there with one.
        if (category.category != ModCategory::kPacks || !category.mods.empty()) {
            tabs_.push_back({category.name, category.label + (category.category ? count : "")});
        } else if (tab_ == category.name) {
            tab_ = categories_.front().name;
        }
    }

    rows_.clear();
    summary_.clear();
    emptyText_.clear();
    isRotating_ = false;
    const Category& category = chosen();
    if (!category.category) {
        emptyText_ = "Soundtracks do not work yet. They come to a later version of ReTricky, "
                     "together with the jukebox.";
        return;
    }
    if (category.mods.empty()) {
        emptyText_ = "No " + category.many + " yet. Put each " + category.one + " in mods/" +
                     category.name + ", in a folder of its own, then press Refresh.";
        return;
    }

    const mod_choices::Folders found = foldersOf(category);
    const mod_choices::Rotation rotation = choices_.rotation(*category.category, found);
    isRotating_ = !rotation.mods.empty();
    isRandom_ = rotation.isRandom;

    const bool isHighlighting = !highlighted_.empty();
    const mod_choices::Folders& numbered = isHighlighting ? highlighted_ : rotation.mods;
    std::size_t on = 0;
    for (const Mod& mod : category.mods) {
        Row row{mod.title, mod.details, choices_.isOn(*category.category, mod.folder, found), false,
                ""};
        on += row.on ? 1 : 0;

        const auto turn = std::ranges::find(numbered, mod.folder);
        if (turn != numbered.end()) {
            row.highlighted = isHighlighting;
            row.turn = isRotating_ && isRandom_ && !isHighlighting
                           ? "Random"
                           : std::to_string(turn - numbered.begin() + 1);
        }
        rows_.push_back(std::move(row));
    }
    summary_ = describe(category, on, rotation);
}

} // namespace retricky::launcher
