// Settings files: the small part of TOML that ReTricky's settings use.
//
// A settings file is made of sections and values, for example:
//
//     # Comments start with a hash.
//     [display]
//     aspect = "32:9"
//     sun_glare = true
//     brightness = 1.5
//
// Values are text in double quotes, true or false, or numbers. Each value is
// known by its section and name joined with a dot ("display.aspect"). Lines
// that are not understood are kept as problems, with their line number, so
// the caller can log them; the rest of the file is still read.
//
// The game reads its settings from such a file (see game/main/game_settings.h),
// and the launcher will write it.
#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace retricky::core {

class SettingsFile {
  public:
    // Reads settings from text. Never fails: lines it cannot read become
    // problems().
    static SettingsFile fromText(std::string_view text);

    // Reads a file. Returns nothing if it cannot be opened.
    static std::optional<SettingsFile> read(const std::filesystem::path& path);

    // A value's text as written in the file: without quotes for text values.
    // Nothing if the file does not set it.
    std::optional<std::string> text(std::string_view name) const;

    // A true or false value. Nothing if it is not set or is not true or false
    // (then a problem is noted).
    std::optional<bool> yesOrNo(std::string_view name) const;

    // A number. Nothing if it is not set or is not a number (then a problem is
    // noted).
    std::optional<double> number(std::string_view name) const;

    // Every value's name, in the order the file gives them.
    std::vector<std::string> names() const;

    // Lines that could not be read, and values of the wrong kind, described
    // for a log ("line 4: ...").
    const std::vector<std::string>& problems() const {
        return problems_;
    }

  private:
    struct Value {
        std::string text;
        bool quoted = false;
        int line = 0;
    };
    std::map<std::string, Value, std::less<>> values_;
    std::vector<std::string> order_;
    mutable std::vector<std::string> problems_;
};

} // namespace retricky::core
