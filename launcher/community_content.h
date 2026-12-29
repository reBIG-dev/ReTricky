// What the Community screen shows: videos by creators on YouTube, and the newest mods on
// TrickyHub. This reads the texts they come in; community_feed.h gets them.
#pragma once

#include <string>
#include <vector>

namespace retricky::launcher {

struct CommunityVideo {
    std::string id; // As YouTube has it, eleven letters and numbers.
    std::string title;
    std::string date;    // Such as "28 December 2026", or "" if not known.
    std::string picture; // Its picture for the screens (see RmlSdlRenderer), or "".

    // Its page, for the player's web browser.
    std::string address() const;
};

struct CommunityCreator {
    std::string name;
    std::string channel; // The id of the YouTube channel.
    std::vector<CommunityVideo> videos;

    std::string address() const;
};

struct CommunityMod {
    std::string id; // As TrickyHub has it, such as "kaori-anette-board".
    std::string title;
    std::string author;
    std::string pictureAddress; // On TrickyHub, or "".
    std::string picture;        // Its picture for the screens, or "".

    std::string address() const;
};

inline constexpr const char* kTrickyHub = "https://trickyhub.rebig-info.workers.dev/";

// Reads the creators in launcher/community.txt, which says how it is written. Their
// videos are the ones to fall back on.
std::vector<CommunityCreator> creatorsFromText(const std::string& text);

// Reads the feed of a YouTube channel (Atom), newest first. Only videos with the game in
// their title count.
std::vector<CommunityVideo> videosFromFeed(const std::string& feed);

// The videos to show: the newest first, then those to fall back on, up to `most`. Of
// videos with the same title, such as weekly streams, only the first is taken.
std::vector<CommunityVideo> chooseVideos(const std::vector<CommunityVideo>& newest,
                                         const std::vector<CommunityVideo>& others,
                                         std::size_t most);

// Reads TrickyHub's list of mods (JSON).
std::vector<CommunityMod> modsFromAnswer(const std::string& json);

} // namespace retricky::launcher
