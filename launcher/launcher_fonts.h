// The launcher's two fonts, "ReTricky Display" (bold italic, for titles and
// buttons) and "ReTricky Body". No font is shipped: they are taken from the
// theme folder (display.ttf, body.ttf, body-bold.ttf) if the player put fonts there, and
// otherwise from fonts that come with the computer (Arial on Windows and
// macOS, Liberation Sans or DejaVu Sans on Linux).
#pragma once

#include <filesystem>
#include <string>

namespace retricky::launcher {

// Loads both fonts into RmlUi. Returns "" on success, otherwise what is
// missing.
std::string loadFonts(const std::filesystem::path& themeFolder);

} // namespace retricky::launcher
