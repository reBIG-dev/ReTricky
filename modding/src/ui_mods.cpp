#include "retricky/modding/ui_mods.h"

#include "retricky/modding/mod_texts.h"

#include <algorithm>
#include <iterator>
#include <system_error>
#include <utility>

namespace ui_mods {
namespace {

using mod_texts::inSmallLetters;
using mod_texts::utf8;

constexpr std::string_view kCamera = "camera";
constexpr std::string_view kTitle = "title";

// The folders on the way to those two, as in a zip with mods/ui/camera.
constexpr std::array<std::string_view, 3> kOnTheWay = {"retricky", "mods", "ui"};
constexpr int kDeepest = 6;

// HD texture packs name their pictures after the game's own: 16 digits and letters a to f
// (docs/graphics/hd-textures.md).
bool isOfTexturePack(const std::string& name) {
    return name.size() == 20 && name.find_first_not_of("0123456789abcdef") ==
                                    name.size() - std::string_view(".png").size();
}

// What is straight in a folder.
struct Contents {
    std::vector<std::filesystem::path> folders;
    std::vector<std::filesystem::path> presets;
    // Without preview.png, the picture of the mod, and those of texture packs.
    std::vector<std::filesystem::path> pictures;
    bool isTexturePackage = false;
};

Contents contentsOf(const std::filesystem::path& folder) {
    Contents contents;
    std::error_code error;
    std::filesystem::directory_iterator entries(folder, error);
    for (; !error && entries != std::filesystem::directory_iterator(); entries.increment(error)) {
        const std::string name = inSmallLetters(utf8(entries->path().filename()));
        std::error_code ignored;
        if (name.empty() || name.starts_with(".")) {
            continue;
        }
        if (entries->is_directory(ignored)) {
            if (name != "__macosx") { // A Mac adds this one to its zips.
                contents.folders.push_back(entries->path());
            }
        } else if (name.ends_with(".toml")) {
            contents.presets.push_back(entries->path());
        } else if (name.ends_with(".png") && name != "preview.png" && !isOfTexturePack(name)) {
            contents.pictures.push_back(entries->path());
        } else if (name == "texture.json") {
            contents.isTexturePackage = true;
        }
    }
    return contents;
}

bool isOneOf(const std::filesystem::path& folder, const auto& names) {
    return std::ranges::find(names, inSmallLetters(utf8(folder.filename()))) != names.end();
}

// Adds what is in one mod.
class Search {
  public:
    explicit Search(Files& files, const std::filesystem::path& ui) : files_(files), ui_(ui) {}

    void lookInMod(const std::filesystem::path& mod) {
        Contents contents = contentsOf(mod);
        // A readme beside the folder with everything in it.
        if (contents.folders.size() == 1 && contents.presets.empty() && contents.pictures.empty() &&
            !contents.isTexturePackage && !isKnown(contents.folders.front()) &&
            isInside(contents.folders.front(), ui_)) {
            contents = contentsOf(contents.folders.front());
        }

        isTexturePackage_ = contents.isTexturePackage;
        add(contents.presets, files_.cameraPresets);
        // Pictures without a folder "title" could be anything, unless there is nothing else.
        if (contents.presets.empty() && contents.folders.empty() && !isTexturePackage_) {
            add(contents.pictures, files_.titlePictures);
        }
        lookInFolders(contents, 1);
    }

    // In mods/ui/camera and mods/ui/title, each folder is a mod. The files straight in them are the
    // player's own, which the settings find.
    void lookInOwnFolder(const std::filesystem::path& folder) {
        const bool isCamera = isOneOf(folder, std::array{kCamera});
        for (const std::filesystem::path& mod : contentsOf(folder).folders) {
            addAllIn(mod, isCamera, 1);
        }
    }

  private:
    // Also those in folders in it, such as camera/my-cameras/mine.toml.
    void addAllIn(const std::filesystem::path& folder, bool isCamera, int depth) {
        if (depth > kDeepest || !isInside(folder, ui_)) {
            return;
        }
        const Contents contents = contentsOf(folder);
        if (isCamera) {
            add(contents.presets, files_.cameraPresets);
        } else {
            add(contents.pictures, files_.titlePictures);
        }
        for (const std::filesystem::path& inner : contents.folders) {
            addAllIn(inner, isCamera, depth + 1);
        }
    }

    static bool isKnown(const std::filesystem::path& folder) {
        return isOneOf(folder, kOnTheWay) || isOneOf(folder, std::array{kCamera, kTitle});
    }

    void lookInFolders(const Contents& contents, int depth) {
        for (const std::filesystem::path& folder : contents.folders) {
            if (depth > kDeepest || !isKnown(folder) || !isInside(folder, ui_)) {
                continue;
            }
            const bool isCamera = isOneOf(folder, std::array{kCamera});
            if (isOneOf(folder, kOnTheWay)) {
                lookInFolders(contentsOf(folder), depth + 1);
            } else if (isCamera || !isTexturePackage_) {
                addAllIn(folder, isCamera, depth);
            }
        }
    }

    void add(const std::vector<std::filesystem::path>& found, std::vector<std::string>& names) {
        for (const std::filesystem::path& file : found) {
            const std::string name = utf8(file.lexically_relative(ui_).generic_u8string());
            if (!name.empty() && isInside(file, ui_)) {
                names.push_back(name);
            }
        }
    }

    Files& files_;
    const std::filesystem::path& ui_;
    bool isTexturePackage_ = false;
};

} // namespace

bool isInside(const std::filesystem::path& path, const std::filesystem::path& folder) {
    std::error_code error;
    const std::filesystem::path real = std::filesystem::canonical(path, error);
    if (error) {
        return false;
    }
    const std::filesystem::path realFolder = std::filesystem::canonical(folder, error);
    const std::filesystem::path relative = real.lexically_relative(realFolder);
    return !error && !relative.empty() && *relative.begin() != "..";
}

Files findIn(const std::filesystem::path& ui) {
    Files files;
    Search search(files, ui);
    for (const std::filesystem::path& mod : contentsOf(ui).folders) {
        if (isOneOf(mod, std::array{kCamera, kTitle})) {
            search.lookInOwnFolder(mod);
        } else if (!isOneOf(mod, kOtherFolders) && isInside(mod, ui)) {
            search.lookInMod(mod);
        }
    }
    std::ranges::sort(files.cameraPresets);
    std::ranges::sort(files.titlePictures);
    return files;
}

} // namespace ui_mods
