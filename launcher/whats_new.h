// The What's New box on the launcher's home screen, read from
// launcher/whats-new.txt beside the launcher (its source is
// launcher/ui/whats-new.txt, which says how it is written).
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace retricky::launcher {

struct WhatsNew {
    // Points that belong together, such as those about the graphics.
    struct Section {
        std::string heading; // Or "".
        std::vector<std::string> points;
    };

    std::string title;        // "" if there is nothing to show: the box is then left out.
    std::string date;         // Shown under the title, or "".
    std::string notesAddress; // The full notes on the web, or "" for the launcher's own tab.
    std::vector<Section> sections;
};

WhatsNew readWhatsNew(const std::filesystem::path& path);

// Same as readWhatsNew, from the file's text.
WhatsNew whatsNewFromText(const std::string& text);

} // namespace retricky::launcher
