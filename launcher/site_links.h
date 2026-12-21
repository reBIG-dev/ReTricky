// The buttons for ReTricky's sites on the launcher's home screen, read from
// launcher/links.txt beside the launcher. The file can be changed without a
// new build: one site per line, written as "Name = https://address".
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace retricky::launcher {

struct SiteLink {
    std::string name;    // Shown on the button.
    std::string address; // Opened in the player's web browser.
};

// Reads the sites in the file, in order. Lines starting with # and lines
// without "=" are skipped, and so are addresses not starting with https://.
std::vector<SiteLink> readSiteLinks(const std::filesystem::path& path);

// Same as readSiteLinks, from the file's text.
std::vector<SiteLink> siteLinksFromText(const std::string& text);

} // namespace retricky::launcher
