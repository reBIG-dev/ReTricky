#include "community_content.h"

#include "json_value.h"
#include "release_notes.h"
#include "trimmed.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <set>
#include <sstream>
#include <string_view>
#include <utility>

namespace retricky::launcher {

namespace {

bool isLetterOrNumber(char letter) {
    return std::isalnum(static_cast<unsigned char>(letter)) != 0;
}

// Ids become part of web addresses and file names, so nothing else may be in them.
bool isPlainId(const std::string& id) {
    return !id.empty() && id.size() <= 100 && std::ranges::all_of(id, [](char letter) {
        return isLetterOrNumber(letter) || letter == '-' || letter == '_';
    });
}

bool isVideoId(const std::string& id) {
    return id.size() == 11 && isPlainId(id);
}

// Only the letters and numbers, in lower case: "SSX Tricky LIVE!" as "ssxtrickylive".
std::string bareText(const std::string& text) {
    std::string bare;
    for (const char letter : text) {
        if (isLetterOrNumber(letter)) {
            bare += static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
        }
    }
    return bare;
}

bool isAboutTheGame(const std::string& title) {
    const std::string bare = bareText(title);
    return bare.find("ssx") != std::string::npos || bare.find("retricky") != std::string::npos ||
           bare.find("opentricky") != std::string::npos;
}

// The text between the first <tag> and </tag>, or "".
std::string insideTag(const std::string& xml, const std::string& tag) {
    const std::string opening = "<" + tag + ">";
    const std::size_t start = xml.find(opening);
    if (start == std::string::npos) {
        return "";
    }
    const std::size_t end = xml.find("</" + tag + ">", start);
    if (end == std::string::npos) {
        return "";
    }
    const std::size_t from = start + opening.size();
    return xml.substr(from, end - from);
}

// Puts back the characters that XML writes in another way, such as &amp; for &.
std::string withoutXmlCodes(const std::string& xml) {
    static const std::pair<std::string_view, char> kCodes[] = {
        {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}};

    std::string text;
    for (std::size_t i = 0; i < xml.size(); ++i) {
        const std::size_t end = xml[i] == '&' ? xml.find(';', i) : std::string::npos;
        if (end == std::string::npos || end - i > 10) {
            text += xml[i];
            continue;
        }

        const std::string code = xml.substr(i + 1, end - i - 1);
        if (code.size() > 1 && code[0] == '#') {
            const bool hex = code[1] == 'x';
            const unsigned long letter =
                std::strtoul(code.c_str() + (hex ? 2 : 1), nullptr, hex ? 16 : 10);
            if (letter > 0 && letter < 0x110000) {
                addLetter(text, static_cast<std::uint32_t>(letter));
            }
        } else {
            for (const auto& [name, letter] : kCodes) {
                if (code == name) {
                    text += letter;
                }
            }
        }
        i = end;
    }
    return text;
}

// A title without what the launcher's fonts cannot show (emoji), and without the tags at
// its end, such as "#gaming #shorts".
std::string tidyTitle(const std::string& title) {
    std::string shown;
    for (std::size_t i = 0; i < title.size(); ++i) {
        const auto byte = static_cast<unsigned char>(title[i]);
        if (byte >= 0xF0) {
            i += 3; // An emoji takes four bytes.
        } else if (byte == 0xEF && title.compare(i, 3, "\xEF\xB8\x8F") == 0) {
            i += 2; // Says that the character before it is an emoji.
        } else {
            shown += title[i];
        }
    }

    std::string_view rest = trimmed(shown);
    while (true) {
        const std::size_t space = rest.rfind(' ');
        const std::size_t lastWord = space == std::string_view::npos ? 0 : space + 1;
        if (lastWord == 0 || rest[lastWord] != '#') {
            return std::string(rest);
        }
        rest = trimmed(rest.substr(0, lastWord));
    }
}

} // namespace

std::string CommunityVideo::address() const {
    return "https://www.youtube.com/watch?v=" + id;
}

std::string CommunityCreator::address() const {
    return "https://www.youtube.com/channel/" + channel;
}

std::string CommunityMod::address() const {
    return std::string(kTrickyHub) + "mod?id=" + id;
}

std::vector<CommunityCreator> creatorsFromText(const std::string& text) {
    std::vector<CommunityCreator> creators;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const std::string_view content = trimmed(line);
        if (content.empty() || content.front() == '#') {
            continue;
        }

        if (content.front() == '[' && content.back() == ']') {
            creators.push_back({std::string(content.substr(1, content.size() - 2)), "", {}});
            continue;
        }

        const std::size_t equals = content.find('=');
        if (creators.empty() || equals == std::string_view::npos) {
            continue;
        }

        const std::string_view key = trimmed(content.substr(0, equals));
        const std::string_view value = trimmed(content.substr(equals + 1));
        if (key == "Channel") {
            creators.back().channel = value;
        } else if (key == "Video") {
            const std::size_t bar = value.find('|');
            const std::string id(trimmed(value.substr(0, bar)));
            if (bar != std::string_view::npos && isVideoId(id)) {
                creators.back().videos.push_back(
                    {id, std::string(trimmed(value.substr(bar + 1))), "", ""});
            }
        }
    }

    std::erase_if(creators,
                  [](const CommunityCreator& creator) { return !isPlainId(creator.channel); });
    return creators;
}

std::vector<CommunityVideo> videosFromFeed(const std::string& feed) {
    static const std::string kEntry = "<entry>";
    std::vector<CommunityVideo> videos;
    std::size_t start = feed.find(kEntry);
    while (start != std::string::npos) {
        const std::size_t next = feed.find(kEntry, start + kEntry.size());
        const std::string entry = feed.substr(start, next - start);
        start = next;

        const std::string id = insideTag(entry, "yt:videoId");
        const std::string title = withoutXmlCodes(insideTag(entry, "title"));
        if (isVideoId(id) && isAboutTheGame(title)) {
            videos.push_back({id, tidyTitle(title), dateText(insideTag(entry, "published")), ""});
        }
    }
    return videos;
}

std::vector<CommunityVideo> chooseVideos(const std::vector<CommunityVideo>& newest,
                                         const std::vector<CommunityVideo>& others,
                                         std::size_t most) {
    std::vector<CommunityVideo> chosen;
    std::set<std::string> taken; // Ids and bare titles.
    for (const std::vector<CommunityVideo>* videos : {&newest, &others}) {
        for (const CommunityVideo& video : *videos) {
            const std::string title = bareText(video.title);
            if (chosen.size() < most && !taken.contains(video.id) && !taken.contains(title)) {
                chosen.push_back(video);
                taken.insert(video.id);
                taken.insert(title);
            }
        }
    }
    return chosen;
}

std::vector<CommunityMod> modsFromAnswer(const std::string& json) {
    // TrickyHub gives these fields of each mod in this order.
    std::vector<CommunityMod> mods;
    std::size_t position = json.find("\"mods\"");
    while (position != std::string::npos) {
        const auto id = nextValue(json, "id", position);
        const auto title = nextValue(json, "title", position);
        const auto author = nextValue(json, "username", position);
        const auto picture = nextValue(json, "thumbnailUrl", position);
        if (!id || !title || !author || !picture) {
            break;
        }

        // Pictures only from TrickyHub itself.
        const bool safePicture = picture->rfind(kTrickyHub, 0) == 0;
        if (isPlainId(*id) && !title->empty()) {
            mods.push_back({*id, tidyTitle(*title), *author, safePicture ? *picture : "", ""});
        }
    }
    return mods;
}

} // namespace retricky::launcher
