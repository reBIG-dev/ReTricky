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

std::string lowerCase(std::string text) {
    std::ranges::transform(text, text.begin(), [](char letter) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    });
    return text;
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
    return (isShort ? "https://www.youtube.com/shorts/" : "https://www.youtube.com/watch?v=") + id;
}

std::string CommunityMod::address() const {
    return std::string(kTrickyHub) + "mod?id=" + id;
}

std::string GalleryPicture::address() const {
    return std::string(kTrickyHub) + "gallery?p=" + id;
}

std::string CommunityMod::downloadAddress() const {
    return std::string(kTrickyHub) + "api/v1/mods/" + id + "/download";
}

std::string CommunityMod::folder() const {
    static const std::pair<std::string_view, const char*> kFolders[] = {{"Maps", "maps"},
                                                                        {"Outfits", "skins"},
                                                                        {"Boards", "boards"},
                                                                        {"Soundtracks", "music"},
                                                                        {"UI", "ui"}};
    for (const auto& [name, place] : kFolders) {
        if (category == name) {
            return place;
        }
    }
    return "";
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
                CommunityVideo video;
                video.id = id;
                video.title = trimmed(value.substr(bar + 1));
                video.creator = creators.back().name;
                creators.back().videos.push_back(std::move(video));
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
            CommunityVideo video;
            video.id = id;
            video.title = tidyTitle(title);
            video.published = insideTag(entry, "published");
            video.isShort = entry.find("youtube.com/shorts/" + id) != std::string::npos;
            videos.push_back(std::move(video));
        }
    }
    return videos;
}

std::vector<CommunityVideo> newestVideos(const std::vector<CommunityCreator>& creators) {
    std::vector<CommunityVideo> newest;
    for (const CommunityCreator& creator : creators) {
        std::vector<CommunityVideo> videos = creator.videos;
        std::ranges::stable_sort(videos, std::ranges::greater{}, &CommunityVideo::published);

        std::set<std::string> taken; // Ids and bare titles.
        for (CommunityVideo& video : videos) {
            const std::string title = bareText(video.title);
            if (!taken.contains(video.id) && !taken.contains(title)) {
                taken.insert(video.id);
                taken.insert(title);
                newest.push_back(std::move(video));
            }
        }
    }
    std::ranges::stable_sort(newest, std::ranges::greater{}, &CommunityVideo::published);
    return newest;
}

std::vector<CommunityMod> modsFromAnswer(const std::string& json) {
    std::vector<CommunityMod> mods;
    for (const std::string& entry : objectsIn(json, "mods")) {
        const auto text = [&entry](const char* key) {
            std::size_t start = 0;
            return nextValue(entry, key, start).value_or("");
        };
        const auto number = [&text](const char* key) {
            return static_cast<std::uint64_t>(std::strtoull(text(key).c_str(), nullptr, 10));
        };

        CommunityMod mod;
        mod.id = text("id");
        mod.title = tidyTitle(text("title"));
        if (!isPlainId(mod.id) || mod.title.empty()) {
            continue;
        }

        mod.version = text("version");
        mod.category = text("category");
        for (const std::string& type : textsIn(entry, "types")) {
            mod.types += (mod.types.empty() ? "" : ", ") + type;
        }
        mod.ports = textsIn(entry, "ports");
        mod.author = text("username");
        mod.description = tidyTitle(text("description"));
        mod.longDescription = tidyTitle(text("longDescription"));
        mod.tags = textsIn(entry, "tags");
        mod.fileName = text("fileName");
        mod.size = number("sizeBytes");
        mod.downloads = number("downloads");
        mod.likes = number("likes");
        mod.favourites = number("favourites");
        mod.created = text("createdAt");
        mod.updated = text("updatedAt");

        std::vector<std::string> pictures = textsIn(entry, "imageUrls");
        pictures.insert(pictures.begin(), text("thumbnailUrl"));
        for (const std::string& address : pictures) {
            // Only from TrickyHub itself, and each once.
            const bool known = std::ranges::find(mod.pictures, address, &ModPicture::address) !=
                               mod.pictures.end();
            if (address.starts_with(kTrickyHub) && !known) {
                mod.pictures.push_back({address, ""});
            }
        }
        mods.push_back(std::move(mod));
    }
    return mods;
}

std::vector<GalleryPicture> galleryFromAnswer(const std::string& json) {
    std::vector<GalleryPicture> pictures;
    for (const std::string& entry : objectsIn(json, "pictures")) {
        const auto text = [&entry](const char* key) {
            std::size_t start = 0;
            return nextValue(entry, key, start).value_or("");
        };
        const GalleryPicture picture{text("id"), tidyTitle(text("title")), text("username"),
                                     text("smallImageUrl"), ""};
        if (isPlainId(picture.id) && picture.pictureAddress.starts_with(kTrickyHub)) {
            pictures.push_back(picture);
        }
    }
    return pictures;
}

std::vector<CommunityMod> chooseMods(const std::vector<CommunityMod>& mods,
                                     const std::string& folder, const std::string& search,
                                     ModOrder order) {
    std::vector<CommunityMod> chosen;
    for (const CommunityMod& mod : mods) {
        if (!folder.empty() && mod.folder() != folder) {
            continue;
        }

        std::string searched = mod.title + " " + mod.author + " " + mod.category + " " + mod.types;
        for (const std::string& tag : mod.tags) {
            searched += " " + tag;
        }
        searched = lowerCase(searched);

        std::istringstream words(lowerCase(search));
        std::string word;
        bool found = true;
        while (words >> word) {
            found = found && searched.find(word) != std::string::npos;
        }
        if (found) {
            chosen.push_back(mod);
        }
    }

    const auto sortBy = [&chosen](auto field) {
        std::ranges::stable_sort(chosen, std::ranges::greater{}, field);
    };
    sortBy(&CommunityMod::created); // Also the order of those with as many downloads or likes.
    if (order == ModOrder::kUpdated) {
        sortBy(&CommunityMod::updated);
    } else if (order == ModOrder::kDownloads) {
        sortBy(&CommunityMod::downloads);
    } else if (order == ModOrder::kLikes) {
        sortBy(&CommunityMod::likes);
    }
    return chosen;
}

std::string sizeText(std::uint64_t bytes) {
    constexpr std::uint64_t kKilobyte = 1024;
    constexpr std::uint64_t kMegabyte = 1024 * kKilobyte;
    if (bytes < kMegabyte) {
        return std::to_string((bytes + kKilobyte - 1) / kKilobyte) + " KB";
    }
    const std::uint64_t tenths = (bytes * 10 + kMegabyte / 2) / kMegabyte;
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " MB";
}

std::string shortDate(const std::string& date) {
    std::istringstream parts(dateText(date)); // Such as "23 December 2026".
    std::string day;
    std::string month;
    std::string year;
    parts >> day >> month >> year;
    return year.empty() ? "" : day + " " + month.substr(0, 3) + " " + year;
}

std::string shortened(const std::string& text, std::size_t most) {
    std::istringstream words(text);
    std::string word;
    std::string line;
    while (words >> word) {
        if (line.size() + 1 + word.size() > most) {
            return line.empty() ? word.substr(0, most) : line + "...";
        }
        line += (line.empty() ? "" : " ") + word;
    }
    return line;
}

} // namespace retricky::launcher
