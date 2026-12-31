// Gets what the Community screen shows from the web, in the background.
//
// Nothing is asked before the player opens the screen for the first time. Then the
// launcher asks YouTube for the creators' newest videos and Shorts (public feeds, which need
// no account or key) and TrickyHub for its mods and gallery, with the curl program that comes with
// the system.
//
// The answers and the pictures are kept in user-data/community. They show at once the next
// time, and also without a network.
#pragma once

#include "community_content.h"

#include <atomic>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace retricky::launcher {

struct CommunityNews {
    std::vector<CommunityMod> mods;
    std::vector<CommunityVideo> videos;  // Newest first.
    std::vector<GalleryPicture> gallery; // The same.
    bool complete = false;               // Nothing more is coming.
};

class CommunityFeed {
  public:
    // creatorsFile: launcher/community.txt.
    // keptFolder: where answers and pictures are kept.
    CommunityFeed(const std::filesystem::path& creatorsFile, std::filesystem::path keptFolder);
    // Stops what is still being fetched.
    ~CommunityFeed();

    CommunityFeed(const CommunityFeed&) = delete;
    CommunityFeed& operator=(const CommunityFeed&) = delete;

    // The Community screen is open. The first time, this starts asking.
    void open();

    // What to show, each time there is something new since the last call.
    std::optional<CommunityNews> takeNews();

    // Whether everything has come, or will not.
    bool finished() const {
        return finished_;
    }

  private:
    void fetch();
    // Gives the news to takeNews, with the pictures that are there.
    void publish(CommunityNews news);
    // What the kept answers say.
    CommunityNews readKept() const;
    void fetchPictures(const CommunityNews& news);
    // Fetches a file into the kept folder. If that fails, an older one stays.
    void download(const std::string& address, const std::string& fileName);

    std::vector<CommunityCreator> creators_; // As in community.txt.
    std::filesystem::path folder_;
    std::thread worker_;
    std::atomic<bool> stopping_ = false;
    std::atomic<bool> finished_ = false;
    std::mutex lock_; // For news_.
    std::optional<CommunityNews> news_;
};

} // namespace retricky::launcher
