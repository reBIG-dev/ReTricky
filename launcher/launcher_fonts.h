// The launcher's two fonts:
//   "ReTricky Display"  headings and buttons: Bullet SmallCaps
//   "ReTricky Body"     all other text: Eurostile Extended Bold
// Neither is shipped (both are sold fonts): they are used when installed on
// the computer, or when the player puts them in the theme folder as
// display.ttf and body.ttf (or .otf). Without them the computer's own fonts
// stand in: Arial on Windows and macOS, Liberation Sans or DejaVu Sans on
// Linux.
#pragma once

#include <filesystem>
#include <string>

namespace retricky::launcher {

// Loads both fonts into RmlUi. Returns "" on success, otherwise what is
// missing.
std::string loadFonts(const std::filesystem::path& themeFolder);

} // namespace retricky::launcher
