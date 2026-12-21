// The launcher's fonts: "ReTricky Display" (bold italic, for titles and
// buttons), "ReTricky Body", and "ReTricky Settings" for the settings screen.
// No font is shipped: they are taken from the theme folder (display.ttf,
// body.ttf, body-bold.ttf, settings.ttf) if the player put fonts there, and
// otherwise from fonts on the computer (Arial on Windows and macOS,
// Liberation Sans or DejaVu Sans on Linux). The settings font is the game's
// menu lettering, menu-font.ttf in the launcher folder (made with
// tools/fonts), unless the theme folder has a settings.ttf.
#pragma once

#include <filesystem>
#include <string>

namespace retricky::launcher {

// Loads the fonts into RmlUi. Returns "" on success, otherwise what is
// missing.
std::string loadFonts(const std::filesystem::path& themeFolder,
                      const std::filesystem::path& launcherFolder);

} // namespace retricky::launcher
