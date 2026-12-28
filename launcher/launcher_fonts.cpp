#include "launcher_fonts.h"

#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/Log.h>

#include <SDL3/SDL.h>

#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <cctype>
#include <optional>
#include <vector>

namespace retricky::launcher {

namespace {

// Folders where the computer keeps its fonts.
std::vector<std::filesystem::path> fontFolders() {
    std::vector<std::filesystem::path> folders;
#ifdef _WIN32
    const char* windows = SDL_getenv("WINDIR");
    folders.push_back(std::filesystem::path(windows ? windows : "C:\\Windows") / "Fonts");

    // Fonts installed for one person only.
    if (const char* own = SDL_getenv("LOCALAPPDATA")) {
        folders.push_back(std::filesystem::path(own) / "Microsoft" / "Windows" / "Fonts");
    }
#elif defined(__APPLE__)
    folders.push_back("/System/Library/Fonts/Supplemental");
    folders.push_back("/Library/Fonts");

    if (const char* home = SDL_getenv("HOME")) {
        folders.push_back(std::filesystem::path(home) / "Library" / "Fonts");
    }
#else
    // Every Linux system sorts its fonts into folders in its own way, so all of
    // the folders inside these are used too.
    std::vector<std::filesystem::path> roots = {"/usr/share/fonts", "/usr/local/share/fonts"};
    if (const char* home = SDL_getenv("HOME")) {
        roots.push_back(std::filesystem::path(home) / ".local" / "share" / "fonts");
        roots.push_back(std::filesystem::path(home) / ".fonts");
    }

    for (const std::filesystem::path& root : roots) {
        folders.push_back(root);

        std::error_code problem;
        std::filesystem::recursive_directory_iterator entry(
            root, std::filesystem::directory_options::skip_permission_denied, problem);
        for (; !problem && entry != std::filesystem::recursive_directory_iterator();
             entry.increment(problem)) {
            std::error_code ignored;
            if (entry->is_directory(ignored)) {
                folders.push_back(entry->path());
            }
        }
    }
#endif
    return folders;
}

// Lower case, without spaces, dashes or underscores: "Eurostile-Extended Bold"
// becomes "eurostileextendedbold".
std::string squashed(const std::string& text) {
    std::string result;
    for (const char c : text) {
        if (c != ' ' && c != '-' && c != '_') {
            result += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    return result;
}

// A font file's family and style names, as one squashed text, if it has
// ordinary letters. Some fonts keep their letters where Unicode has none (old
// "symbol" fonts) and would show no text at all; those give nothing.
std::optional<std::string> namesIfReadable(const std::filesystem::path& path) {
    FT_Library library = nullptr;
    if (FT_Init_FreeType(&library) != 0) {
        return std::nullopt;
    }

    std::optional<std::string> names;
    FT_Face face = nullptr;
    if (FT_New_Face(library, path.string().c_str(), 0, &face) == 0) {
        bool letters = FT_Select_Charmap(face, FT_ENCODING_UNICODE) == 0;
        for (const char letter : std::string("SettingsDisplayGameBack0123%")) {
            if (FT_Get_Char_Index(face, static_cast<unsigned char>(letter)) == 0) {
                letters = false;
            }
        }

        if (letters) {
            names = squashed(std::string(face->family_name ? face->family_name : "") +
                             (face->style_name ? face->style_name : ""));
        }

        FT_Done_Face(face);
    }

    FT_Done_FreeType(library);
    return names;
}

bool isFontFile(const std::filesystem::path& path) {
    const std::string type = squashed(path.extension().string());
    return type == ".ttf" || type == ".otf" || type == ".ttc";
}

// What a font should be called. Each part lists the ways font makers write
// it; "Eurostile Extended Bold" is also sold as "Eurostile LT Std Bold Ex2".
using FontName = std::vector<std::vector<std::string>>;

// How many parts of the name the text has, or -1 if it lacks the first part
// (the font's own name, such as "eurostile").
int partsFound(const std::string& text, const FontName& name) {
    int found = 0;
    for (const std::vector<std::string>& ways : name) {
        const bool has = std::any_of(ways.begin(), ways.end(), [&text](const std::string& way) {
            return text.find(way) != std::string::npos;
        });

        if (has) {
            ++found;
        } else if (found == 0) {
            return -1;
        }
    }

    return found;
}

// Finds a font: the theme folder's file (display.ttf and so on) if it is
// there, otherwise an installed font whose file name or family and style
// names have every part of the name. A near miss (such as "Eurostar Black
// Extended") is not used: the stand-in font looks better than the wrong one.
// Only files whose name holds the font's own name (such as "eurostile") are
// opened.
std::filesystem::path findFont(const std::filesystem::path& themeFolder,
                               const std::string& themeName, const FontName& name) {
    for (const char* type : {".ttf", ".otf"}) {
        const std::filesystem::path path = themeFolder / (themeName + type);
        if (std::filesystem::exists(path) && namesIfReadable(path)) {
            return path;
        }
    }

    const std::string& start = name.front().front();
    for (const std::filesystem::path& folder : fontFolders()) {
        std::error_code problem;
        for (const auto& entry : std::filesystem::directory_iterator(folder, problem)) {
            const std::filesystem::path& path = entry.path();
            const std::string fileName = squashed(path.stem().string());
            if (!isFontFile(path) || fileName.find(start) == std::string::npos) {
                continue;
            }

            const std::optional<std::string> names = namesIfReadable(path);
            if (!names) {
                continue;
            }

            const int found = std::max(partsFound(fileName, name), partsFound(*names, name));
            Rml::Log::Message(Rml::Log::LT_INFO, "Font %s (%s) has %d of %d parts of the name.",
                              path.string().c_str(), names->c_str(), std::max(found, 0),
                              static_cast<int>(name.size()));
            if (found == static_cast<int>(name.size())) {
                return path;
            }
        }
    }

    return {};
}

// The first of these fonts that the computer has, or else any bold font.
std::filesystem::path findStandIn(const std::vector<std::string>& files) {
    const std::vector<std::filesystem::path> folders = fontFolders();

    for (const std::string& file : files) {
        for (const std::filesystem::path& folder : folders) {
            if (std::filesystem::exists(folder / file)) {
                return folder / file;
            }
        }
    }

    for (const std::filesystem::path& folder : folders) {
        std::error_code problem;
        for (const auto& entry : std::filesystem::directory_iterator(folder, problem)) {
            const bool bold =
                squashed(entry.path().stem().string()).find("bold") != std::string::npos;
            if (bold && isFontFile(entry.path()) && namesIfReadable(entry.path())) {
                return entry.path();
            }
        }
    }

    return {};
}

// Loads one font file as the whole family: upright and italic, plain and
// bold all use it.
bool loadAsFamily(const std::filesystem::path& path, const std::string& family) {
    bool loaded = !path.empty();
    for (const Rml::Style::FontStyle style :
         {Rml::Style::FontStyle::Normal, Rml::Style::FontStyle::Italic}) {
        for (const Rml::Style::FontWeight weight :
             {Rml::Style::FontWeight::Normal, Rml::Style::FontWeight::Bold}) {
            loaded = loaded && Rml::LoadFontFace(path.string(), family, style, weight);
        }
    }
    return loaded;
}

} // namespace

std::string loadFonts(const std::filesystem::path& themeFolder) {
    std::filesystem::path display = findFont(themeFolder, "display", {{"bullet"}, {"smallcaps"}});
    if (display.empty()) {
        display =
            findStandIn({"arialbi.ttf", "Arial Bold Italic.ttf", "LiberationSans-BoldItalic.ttf",
                         "NotoSans-BoldItalic.ttf", "DejaVuSans-BoldOblique.ttf"});
    }

    std::filesystem::path body =
        findFont(themeFolder, "body",
                 {{"eurostile"}, {"extended", "ex2", "boldex", "bdex"}, {"bold", "bd"}});
    if (body.empty()) {
        body = findStandIn({"arialbd.ttf", "Arial Bold.ttf", "LiberationSans-Bold.ttf",
                            "NotoSans-Bold.ttf", "DejaVuSans-Bold.ttf"});
    }

    if (!loadAsFamily(display, "ReTricky Display") || !loadAsFamily(body, "ReTricky Body")) {
        return "Could not find a font to show the launcher's text. Put a .ttf font in " +
               themeFolder.string() + " named display.ttf and body.ttf.";
    }

    return "";
}

} // namespace retricky::launcher
