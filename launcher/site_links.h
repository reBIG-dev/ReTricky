// The buttons for ReTricky's sites in the launcher's top bar, read from
// launcher/links.txt beside the launcher. The file can be changed without a
// new build: one site per line, written as "Name = https://address", with
// "| icon.png" after it for a picture from the launcher/icons folder, and
// "| logo only" after that to leave out the name.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace retricky::launcher {

struct SiteLink {
    std::string name;      // Shown on the button.
    std::string address;   // Opened in the player's web browser.
    std::string icon;      // Its picture, or "".
    bool logoOnly = false; // The button shows only the picture, not the name.
};

// Reads the sites in the file, in order. A picture that is not there is left out. Lines starting
// with # and lines without "=" are skipped, and so are addresses not starting with https://.
std::vector<SiteLink> readSiteLinks(const std::filesystem::path& path);

// Same as readSiteLinks, from the file's text; the pictures are as written there.
std::vector<SiteLink> siteLinksFromText(const std::string& text);

} // namespace retricky::launcher
