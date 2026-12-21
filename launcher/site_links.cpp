#include "site_links.h"

#include <fstream>
#include <sstream>
#include <string_view>

namespace retricky::launcher {

namespace {

std::string_view trimmed(std::string_view text) {
    const std::string_view spaces = " \t\r";
    const std::size_t first = text.find_first_not_of(spaces);
    if (first == std::string_view::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(spaces);
    return text.substr(first, last - first + 1);
}

} // namespace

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
        const std::string_view address = trimmed(content.substr(equals + 1));
        // Only web pages: the address is handed to the system to open.
        if (name.empty() || address.substr(0, 8) != "https://") {
            continue;
        }
        links.push_back({std::string(name), std::string(address)});
    }
    return links;
}

std::vector<SiteLink> readSiteLinks(const std::filesystem::path& path) {
    std::ifstream file(path);
    std::ostringstream text;
    text << file.rdbuf();
    return siteLinksFromText(text.str());
}

} // namespace retricky::launcher
