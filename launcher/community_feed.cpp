#include "community_feed.h"

#include "system_programs.h"

#include <SDL3/SDL.h>

#include <chrono>
#include <fstream>
#include <set>
#include <sstream>
#include <system_error>
#include <utility>

namespace retricky::launcher {

namespace {

// How many videos of each creator, and how many mods, the screen has room for.
constexpr std::size_t kVideosEach = 3;
constexpr std::size_t kMods = 4;

// How long to wait before looking again whether curl is done.
constexpr std::chrono::milliseconds kLookAgain{20};

constexpr const char* kModsFile = "mods.json";

std::string readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

std::string feedFile(const CommunityCreator& creator) {
    return creator.channel + ".xml";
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
std::string pictureFile(const CommunityMod& mod) {
    std::string name = "mod-" + mod.id + "-";
    for (const char letter : mod.pictureAddress.substr(mod.pictureAddress.rfind('/') + 1)) {
        const bool plain = (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') ||
                           (letter >= '0' && letter <= '9') || letter == '.' || letter == '-';
        name += plain ? letter : '_';
    }
    return name;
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

    for (CommunityCreator& creator : news.creators) {
        for (CommunityVideo& video : creator.videos) {
            video.picture = pictureOf(pictureFile(video));
        }
    }
    for (CommunityMod& mod : news.mods) {
        mod.picture = pictureOf(pictureFile(mod));
    }

    const std::lock_guard<std::mutex> guard(lock_);
    news_ = std::move(news);
}

CommunityNews CommunityFeed::readKept() const {
    CommunityNews news;
    for (CommunityCreator creator : creators_) {
        const auto newest = videosFromFeed(readFile(folder_ / feedFile(creator)));
        creator.videos = chooseVideos(newest, creator.videos, kVideosEach);
        news.creators.push_back(std::move(creator));
    }

    news.mods = modsFromAnswer(readFile(folder_ / kModsFile));
    if (news.mods.size() > kMods) {
        news.mods.resize(kMods);
    }
    return news;
}

void CommunityFeed::fetch() {
    std::error_code problem;
    std::filesystem::create_directories(folder_, problem);

    download(std::string(kTrickyHub) +
                 "api/v1/mods?port=ReTricky&sort=newest&limit=" + std::to_string(kMods),
             kModsFile);
    for (const CommunityCreator& creator : creators_) {
        download("https://www.youtube.com/feeds/videos.xml?channel_id=" + creator.channel,
                 feedFile(creator));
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

    for (const CommunityCreator& creator : news.creators) {
        for (const CommunityVideo& video : creator.videos) {
            fetchOnce(pictureAddress(video), pictureFile(video));
        }
    }
    for (const CommunityMod& mod : news.mods) {
        if (!mod.pictureAddress.empty()) {
            fetchOnce(mod.pictureAddress, pictureFile(mod));
        }
    }

    // Pictures that are no longer shown would pile up.
    std::error_code problem;
    std::vector<std::filesystem::path> old;
    for (const auto& entry : std::filesystem::directory_iterator(folder_, problem)) {
        const std::string name = entry.path().filename().string();
        const bool picture = name.starts_with("video-") || name.starts_with("mod-");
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
    SDL_Process* process = startProgram(
        {systemProgram("curl"), "--silent", "--fail", "--location", "--proto", "=https",
         "--connect-timeout", "10", "--max-time", "30", "--max-filesize", "10000000",
         "--user-agent", "ReTricky-launcher", "--output", unfinished.string(), address},
        SDL_PROCESS_STDIO_NULL);
    if (!process) {
        return;
    }

    int exitCode = -1;
    while (!SDL_WaitProcess(process, false, &exitCode)) {
        if (stopping_) {
            SDL_KillProcess(process, true);
            SDL_WaitProcess(process, true, nullptr);
            exitCode = -1;
            break;
        }
        std::this_thread::sleep_for(kLookAgain);
    }
    SDL_DestroyProcess(process);

    if (exitCode == 0) {
        std::filesystem::rename(unfinished, folder_ / fileName, problem);
    } else {
        std::filesystem::remove(unfinished, problem);
    }
}

} // namespace retricky::launcher
