#include "launcher_fonts.h"

#include <RmlUi/Core/Core.h>

#include <SDL3/SDL.h>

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

} // namespace

std::string loadFonts(const std::filesystem::path& themeFolder) {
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
    if (!display || !body) {
        return "Could not find a font to show the launcher's text. Put a .ttf font in " +
               themeFolder.string() + " named display.ttf and body.ttf.";
    }
    return "";
}

} // namespace retricky::launcher
