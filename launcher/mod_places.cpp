#include "mod_places.h"

#include "mod_finder.h"

#include "retricky/modding/mod_texts.h"
#include "retricky/modding/ui_mods.h"
#include "retricky/settings/game_settings.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <string_view>
#include <system_error>
#include <utility>

namespace retricky::launcher {

namespace {

using mod_texts::inSmallLetters;
using mod_texts::utf8;
using Paths = std::vector<std::filesystem::path>;

constexpr std::string_view kUi = "ui";
constexpr std::string_view kCamera = "camera";
constexpr std::array<std::string_view, 7> kKinds = {"maps",  "skins", "boards",      "packs",
                                                    "music", kUi,     "texturepacks"};
constexpr int kDeepest = 8;

// The name in small letters, as the folders in the mods folder are.
std::string nameOf(const std::filesystem::path& path) {
    return inSmallLetters(utf8(path.filename()));
}

bool isOneOf(const std::filesystem::path& path, const auto& names) {
    return std::ranges::find(names, nameOf(path)) != names.end();
}

// Files that Windows and Macs add by themselves.
bool isOfTheSystem(const std::string& name) {
    return name.starts_with(".") || name == "__macosx" || name == "thumbs.db" ||
           name == "desktop.ini";
}

// Files about a mod, which are not the mod itself.
bool isAboutTheMod(const std::filesystem::path& file) {
    const std::string name = nameOf(file);
    return name == "preview.png" || name == "texture.json" || name.ends_with(".txt") ||
           name.ends_with(".md");
}

bool isPreset(const std::filesystem::path& file) {
    return nameOf(file).ends_with(".toml");
}

// What is straight in a folder.
struct Contents {
    Paths folders;
    Paths files;

    bool hasOnlyFilesAboutIt() const {
        return std::ranges::all_of(files, isAboutTheMod);
    }
    const std::filesystem::path* folder(std::string_view name) const {
        const auto found = std::ranges::find(folders, name, nameOf);
        return found != folders.end() ? &*found : nullptr;
    }
};

Contents contentsOf(const std::filesystem::path& folder) {
    Contents contents;
    std::error_code error;
    std::filesystem::directory_iterator entries(folder, error);
    for (; !error && entries != std::filesystem::directory_iterator(); entries.increment(error)) {
        if (!isOfTheSystem(nameOf(entries->path()))) {
            std::error_code ignored;
            (entries->is_directory(ignored) ? contents.folders : contents.files)
                .push_back(entries->path());
        }
    }
    std::ranges::sort(contents.folders);
    std::ranges::sort(contents.files);
    return contents;
}

// The folder that holds the files, where "Extract all" or a program put it in another one.
std::filesystem::path innermost(std::filesystem::path folder) {
    for (int depth = 0; depth < kDeepest; ++depth) {
        const Contents contents = contentsOf(folder);
        if (contents.folders.size() != 1 || !contents.files.empty()) {
            break;
        }
        folder = contents.folders.front();
    }
    return folder;
}

// A package for v2.0, or a map: its folder stays as it is.
bool isPackage(const std::filesystem::path& folder) {
    std::error_code error;
    return namesPictures(folder) || std::filesystem::is_regular_file(folder / "custom.big", error);
}

// Finds the parts of one unpacked mod.
class Sorter {
  public:
    Sorter(std::string kind, std::string id) : kind_(std::move(kind)), id_(std::move(id)) {}

    std::vector<ModPart> sort(std::filesystem::path folder) {
        for (int depth = 0; depth < kDeepest; ++depth) {
            const Contents contents = contentsOf(folder);
            const std::filesystem::path* mods = contents.folder("mods");
            // Many archives on TrickyHub have one folder for OpenTricky and one for ReTricky.
            const std::filesystem::path* next = contents.folder("retricky");
            if (next == nullptr && mods != nullptr) {
                next = mods;
            } else if (next == nullptr) {
                if (isPackage(folder) || !contents.hasOnlyFilesAboutIt() ||
                    (kind_ == kUi && hasUiFolder(contents))) {
                    break;
                }
                if (addKinds(contents, true)) {
                    return parts_;
                }
                // A mod for another tab with a texture.json has its pictures in folders.
                const bool isDescribed = std::ranges::find(contents.files, "texture.json",
                                                           nameOf) != contents.files.end();
                if (contents.folders.size() != 1 || (isDescribed && kind_ != kUi)) {
                    break;
                }
                next = &contents.folders.front(); // Around the mod, as most archives have.
            }

            addExtras(contents);
            folder = *next;
            if (next == mods && addKinds(contentsOf(folder), false)) {
                return parts_;
            }
        }

        if (kind_ == kUi) {
            addUiMod(folder, id_, 0);
        } else {
            add(folder, {}, kind_, id_);
        }
        return parts_;
    }

  private:
    static bool hasUiFolder(const Contents& contents) {
        return std::ranges::any_of(contents.folders, isUiFolder);
    }
    static bool isUiFolder(const std::filesystem::path& folder) {
        return isOneOf(folder, ui_mods::kOtherFolders);
    }

    void addExtras(const Contents& contents) {
        std::ranges::copy_if(contents.files, std::back_inserter(extras_), isAboutTheMod);
    }

    void add(const std::filesystem::path& from, Paths files, const std::string& place,
             const std::string& name) {
        // Not a name that the settings could not keep, or that says nothing.
        const bool isUsable = settings::isFileInMods(name) && !name.starts_with(".") &&
                              inSmallLetters(name) != "retricky";
        parts_.push_back({from, std::move(files), extras_, place, isUsable ? name : id_});
    }

    // Folders such as "ui" and "boards". Returns false if there are none. onlyThose: also if there
    // is another folder, as they could then be anything.
    bool addKinds(const Contents& contents, bool onlyThose) {
        const auto isKind = [](const auto& folder) { return isOneOf(folder, kKinds); };
        const auto count =
            static_cast<std::size_t>(std::ranges::count_if(contents.folders, isKind));
        if (count == 0 || (onlyThose && count != contents.folders.size())) {
            return false;
        }

        addExtras(contents);
        const std::size_t before = parts_.size();
        for (const std::filesystem::path& folder : contents.folders) {
            if (nameOf(folder) == kUi) {
                addUi(folder);
            } else if (isKind(folder)) {
                addAllIn(folder, nameOf(folder), id_);
            }
        }
        return parts_.size() > before;
    }

    // Each folder in there is a mod, and the files straight in it are one too.
    void addAllIn(const std::filesystem::path& folder, const std::string& place,
                  const std::string& name) {
        const Contents contents = contentsOf(folder);
        if (isPackage(folder)) {
            add(folder, {}, place, name);
            return;
        }

        const std::size_t extrasBefore = extras_.size();
        if (contents.hasOnlyFilesAboutIt()) {
            addExtras(contents);
        } else {
            const auto presets = std::ranges::count_if(contents.files, isPreset);
            const auto preset = std::ranges::find_if(contents.files, isPreset);
            const bool isOnePreset = nameOf(folder) == kCamera && presets == 1;
            add(folder, contents.files, place, isOnePreset ? utf8(preset->stem()) : name);
        }
        for (const std::filesystem::path& mod : contents.folders) {
            add(innermost(mod), {}, place, utf8(mod.filename()));
        }
        extras_.resize(extrasBefore);
    }

    // A folder "ui": those for title screens, cameras and letters, and other mods.
    void addUi(const std::filesystem::path& ui) {
        const Contents contents = contentsOf(ui);
        if (isPackage(ui) || std::ranges::all_of(contents.folders, isUiFolder)) {
            addUiMod(ui, id_, 0);
            return;
        }

        const std::size_t extrasBefore = extras_.size();
        if (contents.hasOnlyFilesAboutIt()) {
            addExtras(contents);
        } else {
            add(ui, contents.files, std::string(kUi), id_);
        }
        for (const std::filesystem::path& folder : contents.folders) {
            if (isUiFolder(folder)) {
                addAllIn(folder, placeInUi(folder), id_);
            } else {
                addUiMod(folder, utf8(folder.filename()), 0);
            }
        }
        extras_.resize(extrasBefore);
    }

    static std::string placeInUi(const std::filesystem::path& folder) {
        return std::string(kUi) + "/" + nameOf(folder);
    }

    // One UI mod.
    void addUiMod(const std::filesystem::path& folder, const std::string& name, int depth) {
        const Contents contents = contentsOf(folder);
        const auto presets = std::ranges::count_if(contents.files, isPreset);
        if (isPackage(folder)) {
            add(folder, {}, std::string(kUi), name);
        } else if (presets > 0 && !hasUiFolder(contents)) {
            const auto preset = std::ranges::find_if(contents.files, isPreset);
            add(folder, {}, std::string(kUi) + "/" + std::string(kCamera),
                presets == 1 ? utf8(preset->stem()) : name);
        } else if (contents.hasOnlyFilesAboutIt() && hasUiFolder(contents) &&
                   std::ranges::all_of(contents.folders, isUiFolder)) {
            const std::size_t partsBefore = parts_.size();
            const std::size_t extrasBefore = extras_.size();
            addExtras(contents);
            for (const std::filesystem::path& part : contents.folders) {
                addAllIn(part, placeInUi(part), name);
            }
            extras_.resize(extrasBefore);
            if (parts_.size() == partsBefore) {
                add(folder, {}, std::string(kUi), name); // They hold nothing.
            }
        } else if (contents.hasOnlyFilesAboutIt() && contents.folders.size() == 1 &&
                   depth < kDeepest) {
            const std::size_t extrasBefore = extras_.size();
            addExtras(contents);
            addUiMod(contents.folders.front(), name, depth + 1);
            extras_.resize(extrasBefore);
        } else {
            add(folder, {}, std::string(kUi), name);
        }
    }

    std::string kind_;
    std::string id_;
    Paths extras_; // Of the folders on the way to where it looks now, the outermost first.
    std::vector<ModPart> parts_;
};

std::filesystem::path pathOf(const std::string& name) {
    return std::u8string(name.begin(), name.end());
}

bool isThere(const std::filesystem::path& path) {
    std::error_code error;
    return std::filesystem::exists(std::filesystem::symlink_status(path, error));
}

} // namespace

std::vector<ModPart> partsOfMod(const std::filesystem::path& unpacked, const std::string& kind,
                                const std::string& id) {
    return Sorter(kind, id).sort(unpacked);
}

std::optional<std::string> putInMods(const ModPart& part, const std::filesystem::path& mods,
                                     const std::string& id) {
    const std::filesystem::path place = mods / pathOf(part.place);
    std::string name = part.name;
    for (int number = 2; isThere(place / pathOf(name)); ++number) {
        name = name == part.name && name != id ? id : id + "-" + std::to_string(number);
    }

    const std::filesystem::path target = place / pathOf(name);
    std::error_code problem;
    std::filesystem::create_directories(place, problem);
    if (part.files.empty()) {
        std::filesystem::rename(part.from, target, problem);
    } else {
        std::filesystem::create_directory(target, problem);
        for (const std::filesystem::path& file : part.files) {
            if (!problem) {
                std::filesystem::rename(file, target / file.filename(), problem);
            }
        }
    }
    if (problem) {
        return std::nullopt;
    }

    // The nearest first. Without them the mod still works.
    for (auto extra = part.extras.rbegin(); extra != part.extras.rend(); ++extra) {
        std::error_code ignored;
        std::filesystem::copy_file(*extra, target / extra->filename(),
                                   std::filesystem::copy_options::skip_existing, ignored);
    }
    return part.place + "/" + name;
}

ModPlaces::ModPlaces(std::filesystem::path file) : file_(std::move(file)) {
    std::ifstream stream(file_, std::ios::binary);
    std::string line;
    while (std::getline(stream, line)) {
        constexpr std::string_view kBetween = " = ";
        const std::size_t end = line.find(kBetween);
        if (line.starts_with("#") || end == std::string::npos) {
            continue;
        }
        const std::string place = line.substr(end + kBetween.size());
        if (settings::isFileInMods(place)) { // Nothing outside the mods folder.
            places_[line.substr(0, end)].push_back(place);
        }
    }
}

std::string ModPlaces::find(const std::string& id, const std::filesystem::path& mods) const {
    const auto found = places_.find(id);
    if (found != places_.end()) {
        for (const std::string& place : found->second) {
            if (isThere(mods / pathOf(place))) {
                return place;
            }
        }
    }
    return "";
}

bool ModPlaces::set(const std::string& id, std::vector<std::string> places) {
    places_[id] = std::move(places);
    std::error_code ignored;
    std::filesystem::create_directories(file_.parent_path(), ignored);

    std::filesystem::path newFile = file_;
    newFile += ".new";
    {
        std::ofstream stream(newFile, std::ios::binary);
        stream
            << "# Where the launcher put the mods from the Community page, in the mods folder.\n";
        for (const auto& [mod, itsPlaces] : places_) {
            for (const std::string& place : itsPlaces) {
                stream << mod << " = " << place << "\n";
            }
        }
        if (!stream) {
            return false;
        }
    }
    std::error_code problem;
    std::filesystem::rename(newFile, file_, problem);
    return !problem;
}

std::vector<MovedPreset> moveNestedPresets(const std::filesystem::path& mods) {
    std::vector<MovedPreset> moved;
    const std::filesystem::path ui = mods / kUi;
    for (const std::filesystem::path& mod : contentsOf(ui).folders) {
        const Contents inMod = contentsOf(mod);
        if (isOneOf(mod, ui_mods::kOtherFolders) || !inMod.files.empty() ||
            inMod.folders.size() != 1 || nameOf(inMod.folders.front()) != kCamera) {
            continue;
        }
        const std::filesystem::path camera = inMod.folders.front();
        const Contents inCamera = contentsOf(camera);
        if (!inCamera.files.empty() || inCamera.folders.size() != 1) {
            continue;
        }
        const std::filesystem::path preset = inCamera.folders.front();
        const std::string name = utf8(preset.filename());
        const std::filesystem::path target = ui / kCamera / preset.filename();
        if (std::ranges::none_of(contentsOf(preset).files, isPreset) ||
            !settings::isFileInMods(name) || !ui_mods::isInside(preset, ui) || isThere(target)) {
            continue;
        }

        const std::string from = utf8(preset.lexically_relative(ui).generic_u8string());
        std::error_code problem;
        std::filesystem::create_directories(target.parent_path(), problem);
        std::filesystem::rename(preset, target, problem);
        if (!problem) {
            moved.push_back({utf8(mod.filename()), from, std::string(kCamera) + "/" + name});
            // These only take away a folder that is empty.
            std::filesystem::remove(camera, problem);
            std::filesystem::remove(mod, problem);
        }
    }
    return moved;
}

} // namespace retricky::launcher
