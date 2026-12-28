#include "whats_new.h"

#include "trimmed.h"

#include <fstream>
#include <sstream>
#include <string_view>

namespace retricky::launcher {

WhatsNew whatsNewFromText(const std::string& text) {
    WhatsNew news;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const std::string_view content = trimmed(line);
        if (content.empty() || content.front() == '#') {
            continue;
        }

        if (content.front() == '-') {
            if (news.sections.empty()) {
                news.sections.emplace_back();
            }

            news.sections.back().points.push_back(
                {WhatsNew::kBullet, std::string(trimmed(content.substr(1)))});
            continue;
        }

        if (content.front() == '[' && content.back() == ']') {
            const std::string_view heading = trimmed(content.substr(1, content.size() - 2));
            news.sections.push_back({std::string(heading), {}});
            continue;
        }

        const std::size_t equals = content.find('=');
        if (equals == std::string_view::npos) {
            continue;
        }

        const std::string_view name = trimmed(content.substr(0, equals));
        const std::string_view value = trimmed(content.substr(equals + 1));
        if (name == "Title") {
            news.title = value;
        } else if (name == "Date") {
            news.date = value;
        } else if (name == "Notes" && value.substr(0, 8) == "https://") {
            news.notesAddress = value; // Only web pages: the system opens it.
        }
    }

    return news;
}

WhatsNew readWhatsNew(const std::filesystem::path& path) {
    std::ifstream file(path);
    std::ostringstream text;
    text << file.rdbuf();
    return whatsNewFromText(text.str());
}

} // namespace retricky::launcher
