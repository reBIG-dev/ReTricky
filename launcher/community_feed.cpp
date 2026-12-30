#include "community_feed.h"

#include "system_programs.h"

#include <fstream>
#include <set>
#include <sstream>
#include <system_error>
#include <utility>

namespace retricky::launcher {

namespace {

// The most mods that are shown, which is also the most that TrickyHub gives at once.
constexpr int kMostMods = 100;
constexpr int kMostGalleryPictures = 40;

constexpr const char* kModsFile = "mods.json";
constexpr const char* kGalleryFile = "gallery.json";

std::string readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

// A creator's two feeds on YouTube: one of everything, and one of the Shorts alone, which
// go further back. The id of the list of Shorts is that of the channel with UUSH for UC.
struct YouTubeFeed {
    std::string address;
    std::string file; // Where it is kept.
};

std::vector<YouTubeFeed> feedsOf(const CommunityCreator& creator) {
    const std::string feeds = "https://www.youtube.com/feeds/videos.xml?";
    std::vector<YouTubeFeed> both = {
        {feeds + "channel_id=" + creator.channel, creator.channel + ".xml"}};
    if (creator.channel.starts_with("UC")) {
        both.push_back({feeds + "playlist_id=UUSH" + creator.channel.substr(2),
                        creator.channel + "-shorts.xml"});
    }
    return both;
}

// A video's picture, 320 x 180.
std::string pictureFile(const CommunityVideo& video) {
    return "video-" + video.id + ".jpg";
}

std::string pictureAddress(const CommunityVideo& video) {
    return "https://i.ytimg.com/vi/" + video.id + "/mqdefault.jpg";
}

// The name has the end of the picture's address in it: a mod's new picture has another
// address, and so another file.
std::string pictureFile(const CommunityMod& mod, const std::string& address) {
    std::string name = "mod-" + mod.id + "-";
    for (const char letter : address.substr(address.rfind('/') + 1)) {
        const bool plain = (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') ||
                           (letter >= '0' && letter <= '9') || letter == '.' || letter == '-';
        name += plain ? letter : '_';
    }
    return name;
}

std::string pictureFile(const GalleryPicture& picture) {
    return "gallery-" + picture.id + ".jpg";
}

} // namespace

CommunityFeed::CommunityFeed(const std::filesystem::path& creatorsFile,
                             std::filesystem::path keptFolder)
    : creators_(creatorsFromText(readFile(creatorsFile))), folder_(std::move(keptFolder)) {}

CommunityFeed::~CommunityFeed() {
    stopping_ = true;
    if (worker_.joinable()) {
        worker_.join();
    }
}

void CommunityFeed::open() {
    if (worker_.joinable()) {
        return;
    }
    publish(readKept());
    worker_ = std::thread(&CommunityFeed::fetch, this);
}

std::optional<CommunityNews> CommunityFeed::takeNews() {
    const std::lock_guard<std::mutex> guard(lock_);
    return std::exchange(news_, std::nullopt);
}

void CommunityFeed::publish(CommunityNews news) {
    std::error_code problem;
    const auto pictureOf = [&](const std::string& file) {
        const bool there = std::filesystem::is_regular_file(folder_ / file, problem);
        return there ? "community:" + file : std::string();
    };

    for (CommunityVideo& video : news.videos) {
        video.picture = pictureOf(pictureFile(video));
    }
    for (GalleryPicture& picture : news.gallery) {
        picture.picture = pictureOf(pictureFile(picture));
    }
    for (CommunityMod& mod : news.mods) {
        for (ModPicture& picture : mod.pictures) {
            picture.picture = pictureOf(pictureFile(mod, picture.address));
        }
    }

    const std::lock_guard<std::mutex> guard(lock_);
    news_ = std::move(news);
}

CommunityNews CommunityFeed::readKept() const {
    std::vector<CommunityCreator> creators = creators_;
    for (CommunityCreator& creator : creators) {
        for (const YouTubeFeed& feed : feedsOf(creator)) {
            for (CommunityVideo& video : videosFromFeed(readFile(folder_ / feed.file))) {
                video.creator = creator.name;
                creator.videos.push_back(std::move(video));
            }
        }
    }

    CommunityNews news;
    news.videos = newestVideos(creators);
    news.mods = modsFromAnswer(readFile(folder_ / kModsFile));
    news.gallery = galleryFromAnswer(readFile(folder_ / kGalleryFile));
    return news;
}

void CommunityFeed::fetch() {
    std::error_code problem;
    std::filesystem::create_directories(folder_, problem);

    download(std::string(kTrickyHub) +
                 "api/v1/mods?port=ReTricky&sort=newest&limit=" + std::to_string(kMostMods),
             kModsFile);
    download(std::string(kTrickyHub) +
                 "api/v1/gallery?limit=" + std::to_string(kMostGalleryPictures),
             kGalleryFile);
    for (const CommunityCreator& creator : creators_) {
        for (const YouTubeFeed& feed : feedsOf(creator)) {
            download(feed.address, feed.file);
        }
    }

    CommunityNews news = readKept();
    publish(news);
    fetchPictures(news);
    news.complete = true;
    publish(std::move(news));
    finished_ = true;
}

void CommunityFeed::fetchPictures(const CommunityNews& news) {
    std::set<std::string> used;
    const auto fetchOnce = [&](const std::string& address, const std::string& file) {
        used.insert(file);
        std::error_code problem;
        if (!std::filesystem::exists(folder_ / file, problem)) {
            download(address, file);
            publish(news);
        }
    };

    // First what is at the top of the screen.
    for (const CommunityMod& mod : news.mods) {
        if (!mod.pictures.empty()) {
            const std::string& address = mod.pictures.front().address;
            fetchOnce(address, pictureFile(mod, address));
        }
    }
    for (const CommunityVideo& video : news.videos) {
        fetchOnce(pictureAddress(video), pictureFile(video));
    }
    for (const GalleryPicture& picture : news.gallery) {
        fetchOnce(picture.pictureAddress, pictureFile(picture));
    }
    for (const CommunityMod& mod : news.mods) {
        for (const ModPicture& picture : mod.pictures) {
            fetchOnce(picture.address, pictureFile(mod, picture.address));
        }
    }

    // Pictures that are no longer shown would pile up.
    std::error_code problem;
    std::vector<std::filesystem::path> old;
    for (const auto& entry : std::filesystem::directory_iterator(folder_, problem)) {
        const std::string name = entry.path().filename().string();
        const bool picture =
            name.starts_with("video-") || name.starts_with("mod-") || name.starts_with("gallery-");
        if (picture && !used.contains(name)) {
            old.push_back(entry.path());
        }
    }
    for (const std::filesystem::path& path : old) {
        std::filesystem::remove(path, problem);
    }
}

void CommunityFeed::download(const std::string& address, const std::string& fileName) {
    if (stopping_) {
        return;
    }

    const std::filesystem::path unfinished = folder_ / "unfinished.tmp";
    std::error_code problem;
    std::filesystem::remove(unfinished, problem);
    const bool fetched =
        runToEnd({systemProgram("curl"), "--silent", "--fail", "--location", "--proto", "=https",
                  "--connect-timeout", "10", "--max-time", "30", "--max-filesize", "10000000",
                  "--user-agent", "ReTricky-launcher", "--output", unfinished.string(), address},
                 stopping_);
    if (fetched) {
        std::filesystem::rename(unfinished, folder_ / fileName, problem);
    } else {
        std::filesystem::remove(unfinished, problem);
    }
}

} // namespace retricky::launcher
