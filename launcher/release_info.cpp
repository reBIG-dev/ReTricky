#include "release_info.h"

#include "json_value.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <tuple>
#include <vector>

namespace retricky::launcher {

namespace {

bool isDigit(char letter) {
    return letter >= '0' && letter <= '9';
}

std::string lowerCase(std::string text) {
    for (char& letter : text) {
        letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    }
    return text;
}

bool endsWith(const std::string& text, const std::string& ending) {
    return text.size() >= ending.size() &&
           text.compare(text.size() - ending.size(), ending.size(), ending) == 0;
}

// Finds the download for a system among the release's files.
std::optional<ReleaseDownload> findDownload(const std::string& json,
                                            const std::string& systemName) {
    // GitHub gives these fields of each file in this order.
    std::size_t position = json.find("\"assets\"");

    while (position != std::string::npos) {
        const auto name = nextValue(json, "name", position);
        const auto size = nextValue(json, "size", position);
        const auto digest = nextValue(json, "digest", position); // "sha256:..."
        const auto address = nextValue(json, "browser_download_url", position);

        if (!name || !size || !digest || !address) {
            break;
        }

        const std::string lowerName = lowerCase(*name);
        const bool forThisSystem =
            lowerName.find(systemName) != std::string::npos && endsWith(lowerName, ".zip");
        if (forThisSystem && digest->rfind("sha256:", 0) == 0) {
            return ReleaseDownload{*name, *address, lowerCase(digest->substr(7)),
                                   std::strtoull(size->c_str(), nullptr, 10)};
        }
    }

    return std::nullopt;
}

} // namespace

std::optional<core::Version> parseVersion(const std::string& tag) {
    std::size_t at = !tag.empty() && (tag[0] == 'v' || tag[0] == 'V') ? 1 : 0;
    std::vector<int> numbers;
    while (true) {
        std::string digits;

        while (at < tag.size() && isDigit(tag[at])) {
            digits += tag[at++];
        }

        if (digits.empty() || digits.size() > 6) {
            return std::nullopt;
        }

        numbers.push_back(std::atoi(digits.c_str()));
        if (at == tag.size()) {
            break;
        }

        if (tag[at++] != '.') {
            return std::nullopt;
        }
    }

    if (numbers.size() < 2 || numbers.size() > 3) {
        return std::nullopt;
    }

    return core::Version{numbers[0], numbers[1], numbers.size() == 3 ? numbers[2] : 0};
}

std::string versionText(const core::Version& version) {
    std::string text = std::to_string(version.major) + "." + std::to_string(version.minor);
    if (version.patch != 0) {
        text += "." + std::to_string(version.patch);
    }
    return text;
}

bool isNewer(const core::Version& a, const core::Version& b) {
    return std::tie(a.major, a.minor, a.patch) > std::tie(b.major, b.minor, b.patch);
}

std::optional<Release> readRelease(const std::string& json, const std::string& systemName) {
    // GitHub gives a release's own fields in this order, with those of its author and
    // its files in between. Without one of them that text is just empty.
    std::size_t position = 0;
    const std::string page = nextValue(json, "html_url", position).value_or("");
    position = 0;
    const std::optional<std::string> tag = nextValue(json, "tag_name", position);
    const std::optional<core::Version> version = tag ? parseVersion(*tag) : std::nullopt;
    if (!version) {
        return std::nullopt;
    }

    Release release;
    release.version = *version;
    release.page = page;
    release.download = findDownload(json, systemName);
    release.name = nextValue(json, "name", position).value_or("");
    release.published = nextValue(json, "published_at", position).value_or("");
    release.notes = nextValue(json, "body", position).value_or("");
    return release;
}

} // namespace retricky::launcher
