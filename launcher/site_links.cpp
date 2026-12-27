#include "site_links.h"

#include "trimmed.h"

#include <fstream>
#include <sstream>
#include <string_view>
#include <system_error>

namespace retricky::launcher {

std::vector<SiteLink> siteLinksFromText(const std::string& text) {
    std::vector<SiteLink> links;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const std::string_view content = trimmed(line);
        if (content.empty() || content.front() == '#') {
            continue;
        }

        const std::size_t equals = content.find('=');
        if (equals == std::string_view::npos) {
            continue;
        }

        const std::string_view name = trimmed(content.substr(0, equals));
        std::string_view address = trimmed(content.substr(equals + 1));
        std::string_view icon;
        bool logoOnly = false;
        if (const std::size_t bar = address.find('|'); bar != std::string_view::npos) {
            icon = trimmed(address.substr(bar + 1));

            if (const std::size_t next = icon.find('|'); next != std::string_view::npos) {
                logoOnly = trimmed(icon.substr(next + 1)) == "logo only";
                icon = trimmed(icon.substr(0, next));
            }

            address = trimmed(address.substr(0, bar));
        }

        // Only web pages: the address is handed to the system to open.
        if (name.empty() || address.substr(0, 8) != "https://") {
            continue;
        }

        links.push_back({std::string(name), std::string(address), std::string(icon), logoOnly});
    }

    return links;
}

std::vector<SiteLink> readSiteLinks(const std::filesystem::path& path) {
    std::ifstream file(path);
    std::ostringstream text;
    text << file.rdbuf();
    std::vector<SiteLink> links = siteLinksFromText(text.str());
    for (SiteLink& link : links) {
        // The screens look for pictures from the launcher folder, where they are.
        const std::filesystem::path icon = std::filesystem::path("icons") / link.icon;
        std::error_code problem;
        const bool found = std::filesystem::is_regular_file(path.parent_path() / icon, problem);
        link.icon = found ? icon.generic_string() : "";
        link.logoOnly = link.logoOnly && found; // Never an empty button.
    }
    return links;
}

} // namespace retricky::launcher
