#include "retricky/settings/players_files.h"

#include "retricky/modding/mod_choices.h"
#include "retricky/modding/mod_texts.h"
#include "retricky/modding/ui_mods.h"
#include "retricky/settings/game_settings.h"
#include "retricky/textures/texture_pack.h"

#include <algorithm>
#include <cctype>
#include <system_error>

namespace retricky::settings {

namespace {

using mod_texts::utf8;

constexpr const char* kFirstTitlePicture = "titlescreen.png";

bool isPng(const std::filesystem::path& file) {
    std::string extension = utf8(file.extension());
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
    return extension == ".png";
}

// The mod's folder and "/", such as "my-mod/" or "title/my-mod/", or "" for a file that is not in a
// mod.
std::string_view modOf(std::string_view name) {
    const std::size_t first = name.find('/') + 1;
    const bool isInTitle = mod_texts::isSame(name.substr(0, first), "title/");
    return name.substr(0, isInTitle ? name.find('/', first) + 1 : first);
}

// Without the folder that all title screens are in.
std::string_view nameOfMod(std::string_view mod) {
    mod.remove_suffix(1);
    return mod.substr(mod.rfind('/') + 1);
}

} // namespace

std::filesystem::path modsFolder(const std::filesystem::path& userData) {
    return userData.parent_path() / "mods";
}

std::filesystem::path texturePacksFolder(const std::filesystem::path& userData) {
    return modsFolder(userData) / "texturepacks";
}

std::filesystem::path titlePicturesFolder(const std::filesystem::path& userData) {
    return modsFolder(userData) / "ui" / "title";
}

PlayersFiles findPlayersFiles(const std::filesystem::path& userData) {
    PlayersFiles found;
    found.texturePacks = textures::packsIn(texturePacksFolder(userData));
    std::erase_if(found.texturePacks, [](const std::string& name) { return !isFileName(name); });
    found.titlePictures = titlePicturesOf(userData);
    found.hasTitleRotation = !mod_choices::Choices(mod_choices::choicesFile(userData))
                                  .rotation(ModCategory::kTitles, found.titlePictures)
                                  .mods.empty();
    found.cameraPresets = cameraPresetsOf(userData);
    return found;
}

std::vector<std::string> titlePicturesOf(const std::filesystem::path& userData) {
    std::vector<std::string> names;
    std::error_code error;
    std::filesystem::directory_iterator files(titlePicturesFolder(userData), error);
    for (; !error && files != std::filesystem::directory_iterator(); files.increment(error)) {
        const std::string name = utf8(files->path().filename());
        // preview.png shows a mod.
        if (isPng(files->path()) && isFileName(name) && !mod_texts::isSame(name, "preview.png")) {
            names.push_back(name);
        }
    }

    std::sort(names.begin(), names.end());
    const auto first = std::find(names.begin(), names.end(), kFirstTitlePicture);
    if (first != names.end()) {
        std::rotate(names.begin(), first, first + 1);
    }

    for (const std::string& name : ui_mods::findIn(modsFolder(userData) / "ui").titlePictures) {
        if (isFileInMods(name)) {
            names.push_back(name);
        }
    }
    return names;
}

std::filesystem::path titlePictureFile(const std::filesystem::path& userData,
                                       const std::string& name) {
    const std::filesystem::path folder =
        modOf(name).empty() ? titlePicturesFolder(userData) : modsFolder(userData) / "ui";
    return folder / std::u8string(name.begin(), name.end());
}

std::string titlePictureLabel(const std::string& name, const std::vector<std::string>& pictures) {
    const std::string_view mod = modOf(name);
    const auto inSameMod = std::count_if(pictures.begin(), pictures.end(),
                                         [mod](const auto& other) { return modOf(other) == mod; });
    return mod.empty() || inSameMod > 1 ? name.substr(name.rfind('/') + 1)
                                        : std::string(nameOfMod(mod));
}

std::optional<std::string> titlePictureFor(std::string_view titleArtwork,
                                           const std::vector<std::string>& pictures) {
    if (titleArtwork == kTitleArtworkOff || titleArtwork == kTitleArtworkReTricky) {
        return std::nullopt;
    }
    const auto chosen = std::find(pictures.begin(), pictures.end(), titleArtwork);
    if (chosen != pictures.end()) {
        return *chosen;
    }
    return pictures.empty() ? std::nullopt : std::optional(pictures.front());
}

} // namespace retricky::settings
