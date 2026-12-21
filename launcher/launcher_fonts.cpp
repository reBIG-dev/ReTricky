#include "launcher_fonts.h"

#include <RmlUi/Core/Core.h>

#include <SDL3/SDL.h>

#include <ft2build.h>
#include FT_FREETYPE_H

#include <vector>

namespace retricky::launcher {

namespace {

// Folders where the computer keeps its fonts.
std::vector<std::filesystem::path> fontFolders() {
    std::vector<std::filesystem::path> folders;
#ifdef _WIN32
    const char* windows = SDL_getenv("WINDIR");
    folders.push_back(std::filesystem::path(windows ? windows : "C:\\Windows") / "Fonts");
#elif defined(__APPLE__)
    folders.push_back("/System/Library/Fonts/Supplemental");
    folders.push_back("/Library/Fonts");
#else
    folders.push_back("/usr/share/fonts/truetype/liberation");
    folders.push_back("/usr/share/fonts/truetype/liberation2");
    folders.push_back("/usr/share/fonts/liberation-sans");
    folders.push_back("/usr/share/fonts/truetype/dejavu");
    folders.push_back("/usr/share/fonts/TTF");
#endif
    return folders;
}

// True if the font file has ordinary letters: some fonts keep their letters
// where Unicode has none (old "symbol" fonts) or are pictures only, and
// would show the settings screen with no text at all.
bool hasLetters(const std::filesystem::path& path) {
    FT_Library library = nullptr;
    if (FT_Init_FreeType(&library) != 0) {
        return false;
    }
    bool letters = false;
    FT_Face face = nullptr;
    if (FT_New_Face(library, path.string().c_str(), 0, &face) == 0) {
        letters = FT_Select_Charmap(face, FT_ENCODING_UNICODE) == 0;
        for (const char letter : std::string("SettingsDisplayGameBack0123%")) {
            if (FT_Get_Char_Index(face, static_cast<unsigned char>(letter)) == 0) {
                letters = false;
            }
        }
        FT_Done_Face(face);
    }
    FT_Done_FreeType(library);
    return letters;
}

// Loads the first font file found, from the theme folder or else the
// computer's font folders, under the given family name.
bool loadFirstFound(const std::filesystem::path& themeFile,
                    const std::vector<std::string>& computerFiles, const std::string& family,
                    Rml::Style::FontStyle style, Rml::Style::FontWeight weight) {
    std::vector<std::filesystem::path> candidates = {themeFile};
    for (const std::filesystem::path& folder : fontFolders()) {
        for (const std::string& file : computerFiles) {
            candidates.push_back(folder / file);
        }
    }
    for (const std::filesystem::path& path : candidates) {
        if (std::filesystem::exists(path) &&
            Rml::LoadFontFace(path.string(), family, style, weight)) {
            return true;
        }
    }
    return false;
}

// The player's own settings font, theme/settings.ttf (or .otf), if it has
// ordinary letters.
std::filesystem::path findThemeSettingsFont(const std::filesystem::path& themeFolder) {
    for (const char* name : {"settings.ttf", "settings.otf"}) {
        const std::filesystem::path path = themeFolder / name;
        if (!std::filesystem::exists(path)) {
            continue;
        }
        if (hasLetters(path)) {
            return path;
        }
        Rml::Log::Message(Rml::Log::LT_WARNING,
                          "The font %s has no ordinary letters; not used for the settings.",
                          path.string().c_str());
    }
    return {};
}

} // namespace

std::string loadFonts(const std::filesystem::path& themeFolder,
                      const std::filesystem::path& launcherFolder) {
    const bool display = loadFirstFound(
        themeFolder / "display.ttf",
        {"arialbi.ttf", "Arial Bold Italic.ttf", "LiberationSans-BoldItalic.ttf",
         "DejaVuSans-BoldOblique.ttf"},
        "ReTricky Display", Rml::Style::FontStyle::Italic, Rml::Style::FontWeight::Bold);
    const bool body = loadFirstFound(
        themeFolder / "body.ttf",
        {"arial.ttf", "Arial.ttf", "LiberationSans-Regular.ttf", "DejaVuSans.ttf"}, "ReTricky Body",
        Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Normal);
    // Bold for buttons and setting names; without it bold text is drawn with
    // the plain font.
    loadFirstFound(
        themeFolder / "body-bold.ttf",
        {"arialbd.ttf", "Arial Bold.ttf", "LiberationSans-Bold.ttf", "DejaVuSans-Bold.ttf"},
        "ReTricky Body", Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Bold);
    // The settings screen's font, "ReTricky Settings": the player's theme
    // font if there is one, else the game's menu lettering that ships with the
    // launcher (assets/fonts/menu-font.ttf), else the body font. Each has one
    // weight, so it stands in for bold too.
    std::filesystem::path settingsFont = findThemeSettingsFont(themeFolder);
    if (settingsFont.empty()) {
        settingsFont = launcherFolder / "menu-font.ttf";
    }
    for (const Rml::Style::FontWeight weight :
         {Rml::Style::FontWeight::Normal, Rml::Style::FontWeight::Bold}) {
        if (!std::filesystem::exists(settingsFont) ||
            !Rml::LoadFontFace(settingsFont.string(), "ReTricky Settings",
                               Rml::Style::FontStyle::Normal, weight)) {
            loadFirstFound(
                themeFolder / "body.ttf",
                {"arial.ttf", "Arial.ttf", "LiberationSans-Regular.ttf", "DejaVuSans.ttf"},
                "ReTricky Settings", Rml::Style::FontStyle::Normal, weight);
        }
    }
    if (!display || !body) {
        return "Could not find a font to show the launcher's text. Put a .ttf font in " +
               themeFolder.string() + " named display.ttf and body.ttf.";
    }
    return "";
}

} // namespace retricky::launcher
