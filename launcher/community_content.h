// What the Community screen shows: the mods on TrickyHub, and videos by creators on YouTube. This
// reads the texts they come in; community_feed.h gets them.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace retricky::launcher {

struct CommunityVideo {
    std::string id; // As YouTube has it, eleven letters and numbers.
    std::string title;
    std::string creator;   // The name of who made it.
    std::string published; // Such as "2026-12-28T18:11:51+00:00", or "" if not known.
    bool isShort = false;  // One of YouTube's Shorts, higher than it is wide.
    std::string picture;   // Its picture for the screens (see RmlSdlRenderer), or "".

    // Its page, for the player's web browser.
    std::string address() const;
};

struct CommunityCreator {
    std::string name;
    std::string channel; // The id of the YouTube channel.
    std::vector<CommunityVideo> videos;
};

struct ModPicture {
    std::string address; // On TrickyHub.
    std::string picture; // For the screens, or "" while it is not there.
};

struct CommunityMod {
    std::string id; // As TrickyHub has it, such as "kaori-anette-board".
    std::string title;
    std::string version;
    std::string category;           // Such as "Boards",
    std::string types;              // and within it, such as "BX, Freestyle", or "".
    std::vector<std::string> ports; // The games it is for: OpenTricky, ReTricky.
    std::string author;
    std::string description;     // One or two sentences.
    std::string longDescription; // As long as its author likes.
    std::vector<std::string> tags;
    std::vector<ModPicture> pictures; // The main one first.
    std::string fileName;             // Of the download, such as "all_boards_anette.zip".
    std::uint64_t size = 0;           // Of the download, in bytes.
    std::uint64_t downloads = 0;
    std::uint64_t likes = 0;
    std::uint64_t favourites = 0;
    std::string created; // Such as "2026-12-23T03:25:13Z".
    std::string updated;

    std::string address() const;
    std::string downloadAddress() const;

    // The folder in the mods folder that this kind of mod goes in, such as "skins", or ""
    // if there is none. TrickyHub also has a folder that the uploader typed: that one is
    // not used, as it could be anything.
    std::string folder() const;
};

// A picture from the game in TrickyHub's gallery, where its members share them.
struct GalleryPicture {
    std::string id;
    std::string title;
    std::string author;
    std::string pictureAddress;
    std::string picture; // For the screens, or "" while it is not there.

    std::string address() const;
};

inline constexpr const char* kTrickyHub = "https://trickyhub.rebig-info.workers.dev/";

// Reads the creators in launcher/community.txt, which says how it is written. Their
// videos are the ones to fall back on.
std::vector<CommunityCreator> creatorsFromText(const std::string& text);

// Reads a feed of YouTube (Atom), newest first. Only videos with the game in their title
// count.
std::vector<CommunityVideo> videosFromFeed(const std::string& feed);

// All the creators' videos, the newest first and those without a date last. Of a creator's
// videos with the same title, such as weekly streams, only the newest is taken.
std::vector<CommunityVideo> newestVideos(const std::vector<CommunityCreator>& creators);

// Reads TrickyHub's list of mods (JSON).
std::vector<CommunityMod> modsFromAnswer(const std::string& json);

// Reads TrickyHub's list of gallery pictures (JSON).
std::vector<GalleryPicture> galleryFromAnswer(const std::string& json);

enum class ModOrder { kNewest, kUpdated, kDownloads, kLikes };

// The mods for a tab of the screen: those that go in `folder` ("" for all) and have the
// words of the search in their title, author, category or tags.
std::vector<CommunityMod> chooseMods(const std::vector<CommunityMod>& mods,
                                     const std::string& folder, const std::string& search,
                                     ModOrder order);

// A size in bytes for people, such as "37.1 MB".
std::string sizeText(std::uint64_t bytes);

// A date such as "23 Dec 2026", from one such as "2026-12-23T03:25:13Z".
std::string shortDate(const std::string& date);

// The text in one line, cut after a word with "..." if it has more than `most` letters.
std::string shortened(const std::string& text, std::size_t most);

} // namespace retricky::launcher
