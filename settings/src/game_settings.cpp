#include "retricky/settings/game_settings.h"

#include "retricky/core/settings_file.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <system_error>

namespace retricky::settings {

namespace {

// Every setting's full name, as written in the file.
const std::vector<std::string> kKnownNames = {
    "display.aspect",        "display.hud_aspect",       "display.menus",
    "display.sun_glare",     "display.sharper_textures", "display.show_screen_edge",
    "game.unlock_everything"};

std::string trueOrFalse(bool value) {
    return value ? "true" : "false";
}

// Reads a number such as "16" or "2.35" that fills the whole text.
std::optional<float> wholeNumber(std::string_view text) {
    if (text.empty()) {
        return std::nullopt;
    }
    const std::string copy(text);
    char* end = nullptr;
    const float value = std::strtof(copy.c_str(), &end);
    if (end != copy.c_str() + copy.size() || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

} // namespace

std::string GameSettings::fileText() const {
    std::string text;
    text += "# ReTricky's settings. The launcher changes these; they can also be changed\n";
    text += "# here. Options given on the game's command line win over them.\n";
    text += "\n";
    text += "[display]\n";
    text += "# The screen's shape, such as \"4:3\" (the game's own), \"16:9\", \"21:9\"\n";
    text += "# or \"32:9\".\n";
    text += "aspect = \"" + aspect + "\"\n";
    text += "# The race HUD's shape, such as \"4:3\" (in the middle of the screen), \"16:9\",\n";
    text += "# or \"full\" (out to the edges of the screen).\n";
    text += "hud_aspect = \"" + hudAspect + "\"\n";
    text += "# \"tv\": the menus a little larger, with the border round their panels off the\n";
    text += "# screen, as a TV showed them. \"full\": the menus whole, border filled in.\n";
    text += std::string("menus = \"") + (menusLikeTv ? "tv" : "full") + "\"\n";
    text += "# The sun's glare when looking towards the sun.\n";
    text += "sun_glare = " + trueOrFalse(sunGlare) + "\n";
    text += "# 16x anisotropic filtering, so the ground stays sharp into the distance.\n";
    text += "# false: the Xbox's own filtering.\n";
    text += "sharper_textures = " + trueOrFalse(sharperTextures) + "\n";
    text += "# Also draw the menu pieces the game parks at the top and bottom edge\n";
    text += "# between screens (a TV hid them).\n";
    text += "show_screen_edge = " + trueOrFalse(showScreenEdge) + "\n";
    text += "\n";
    text += "[game]\n";
    text += "# Every track, rider, outfit and board can be picked (the save is not changed).\n";
    text += "unlock_everything = " + trueOrFalse(unlockEverything) + "\n";
    return text;
}

std::filesystem::path gameSettingsPath(const std::filesystem::path& userData) {
    return userData / "game.toml";
}

ReadResult gameSettingsFromText(std::string_view text) {
    const core::SettingsFile file = core::SettingsFile::fromText(text);
    ReadResult result;
    result.fileFound = true;
    GameSettings& settings = result.settings;

    if (const std::optional<std::string> aspect = file.text("display.aspect")) {
        if (widthOverHeight(*aspect)) {
            settings.aspect = *aspect;
        } else {
            result.messages.push_back("display.aspect should be a shape such as \"16:9\"");
        }
    }
    if (const std::optional<std::string> hudAspect = file.text("display.hud_aspect")) {
        if (*hudAspect == "full" || widthOverHeight(*hudAspect)) {
            settings.hudAspect = *hudAspect;
        } else {
            result.messages.push_back(
                "display.hud_aspect should be a shape such as \"16:9\", or \"full\"");
        }
    }
    if (const std::optional<std::string> menus = file.text("display.menus")) {
        if (*menus == "tv" || *menus == "full") {
            settings.menusLikeTv = *menus == "tv";
        } else {
            result.messages.push_back("display.menus should be \"tv\" or \"full\"");
        }
    }
    settings.sunGlare = file.yesOrNo("display.sun_glare").value_or(settings.sunGlare);
    settings.sharperTextures =
        file.yesOrNo("display.sharper_textures").value_or(settings.sharperTextures);
    settings.showScreenEdge =
        file.yesOrNo("display.show_screen_edge").value_or(settings.showScreenEdge);
    settings.unlockEverything =
        file.yesOrNo("game.unlock_everything").value_or(settings.unlockEverything);

    for (const std::string& name : file.names()) {
        if (std::find(kKnownNames.begin(), kKnownNames.end(), name) == kKnownNames.end()) {
            result.messages.push_back("Unknown setting " + name + " (ignored)");
        }
    }
    // Asked for last: the true/false reads above add their problems to these.
    for (const std::string& problem : file.problems()) {
        result.messages.push_back("In the settings file, " + problem);
    }
    return result;
}

ReadResult readGameSettings(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return ReadResult{};
    }
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    return gameSettingsFromText(text);
}

bool writeGameSettings(const GameSettings& settings, const std::filesystem::path& path) {
    std::error_code error;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), error);
    }
    std::filesystem::path newFile = path;
    newFile += ".new";
    {
        std::ofstream out(newFile, std::ios::binary);
        out << settings.fileText();
        if (!out) {
            return false;
        }
    }
    std::filesystem::rename(newFile, path, error);
    return !error;
}

std::optional<float> widthOverHeight(std::string_view shape) {
    const std::size_t colon = shape.find(':');
    if (colon == std::string_view::npos) {
        return std::nullopt;
    }
    const std::optional<float> width = wholeNumber(shape.substr(0, colon));
    const std::optional<float> height = wholeNumber(shape.substr(colon + 1));
    if (!width || !height || *width <= 0 || *height <= 0) {
        return std::nullopt;
    }
    return *width / *height;
}

} // namespace retricky::settings
