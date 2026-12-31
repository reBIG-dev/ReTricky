#include "community_content.h"

#include "simple_test.h"

#include <fstream>
#include <sstream>

using namespace retricky::launcher;

static std::string entry(const std::string& id, const std::string& title) {
    return "<entry><yt:videoId>" + id + "</yt:videoId><title>" + title +
           "</title><published>2026-12-28T18:11:51+00:00</published></entry>";
}

void readsCreators() {
    const auto creators = creatorsFromText("# A note\n"
                                           "[Somebody]\r\n"
                                           "Channel = UC_abc-1\n"
                                           "Video = aaaaaaaaaaa | SSX | the best of\n"
                                           "Video = too-short | Left out\n"
                                           "[No channel]\n"
                                           "[Bad channel]\n"
                                           "Channel = ../x\n");
    CHECK_EQUAL(creators.size(), 1u);
    CHECK_EQUAL(creators[0].name, "Somebody");
    CHECK_EQUAL(creators[0].channel, "UC_abc-1");
    CHECK_EQUAL(creators[0].videos[0].creator, "Somebody");
    CHECK_EQUAL(creators[0].videos.size(), 1u);
    CHECK_EQUAL(creators[0].videos[0].title, "SSX | the best of");
    CHECK_EQUAL(creators[0].videos[0].address(), "https://www.youtube.com/watch?v=aaaaaaaaaaa");
}

void theShippedFileIsRight() {
    std::ifstream file(CREATORS_FILE);
    std::ostringstream text;
    text << file.rdbuf();
    const auto creators = creatorsFromText(text.str());
    CHECK_EQUAL(creators.size(), 2u);
    for (const CommunityCreator& creator : creators) {
        CHECK_EQUAL(creator.channel.size(), 24u);
        CHECK_EQUAL(creator.videos.size(), 3u);
    }
}

void readsVideosAboutTheGame() {
    const auto videos = videosFromFeed(
        "<feed><title>SSX channel</title>" +
        entry("aaaaaaaaaaa", "SSX Tricky &amp; friends \xF0\x9F\x98\xAD #fyp #ssx") +
        entry("bbbbbbbbbbb", "Another game") + entry("ccccccccccc", "How to install Open Tricky") +
        entry("bad\"id<>&;", "SSX") + "</feed>");
    CHECK_EQUAL(videos.size(), 2u);
    CHECK_EQUAL(videos[0].title, "SSX Tricky & friends");
    CHECK_EQUAL(videos[0].published, "2026-12-28T18:11:51+00:00");
    CHECK(!videos[0].isShort);
    CHECK_EQUAL(videos[1].id, "ccccccccccc");
    CHECK(videosFromFeed("").empty());
    CHECK(videosFromFeed("<entry><title>SSX").empty());
}

void knowsShorts() {
    const auto videos =
        videosFromFeed("<entry><yt:videoId>aaaaaaaaaaa</yt:videoId><title>SSX</title>"
                       "<link href=\"https://www.youtube.com/shorts/aaaaaaaaaaa\"/></entry>");
    CHECK_EQUAL(videos.size(), 1u);
    CHECK(videos[0].isShort);
    CHECK_EQUAL(videos[0].address(), "https://www.youtube.com/shorts/aaaaaaaaaaa");
}

static CommunityVideo video(const std::string& id, const std::string& title,
                            const std::string& published) {
    CommunityVideo made;
    made.id = id;
    made.title = title;
    made.published = published;
    return made;
}

void showsNewestVideosFirstWithoutRepeats() {
    const std::vector<CommunityCreator> creators = {
        {"A",
         "",
         {video("1", "Old one", ""), video("2", "SSX LIVE!", "2026-12-01"),
          video("3", "SSX live", "2026-12-20"), video("3", "Again", "2026-12-20")}},
        {"B", "", {video("4", "SSX live", "2026-12-10")}}};
    const auto videos = newestVideos(creators);
    CHECK_EQUAL(videos.size(), 3u);
    CHECK_EQUAL(videos[0].id, "3");
    CHECK_EQUAL(videos[1].id, "4");
    CHECK_EQUAL(videos[2].id, "1");
}

void readsMods() {
    const auto mods = modsFromAnswer(
        R"({"mods":[{"id":"a-board","title":"A \"Board\"","version":"v1.2","category":"Boards",)"
        R"("types":["BX","Alpine"],"ports":["OpenTricky","ReTricky"],)"
        R"("author":{"username":"Someone"},"description":"A } or ] in a text","tags":["red"],)"
        R"("changelog":[{"version":"v9"}],)"
        R"("thumbnailUrl":"https://trickyhub.rebig-info.workers.dev/api/a.png",)"
        R"("imageUrls":["https://trickyhub.rebig-info.workers.dev/api/a.png",)"
        R"("https://trickyhub.rebig-info.workers.dev/api/b.png","http://x/y.png"],)"
        R"("download":{"fileName":"a.zip","sizeBytes":5775696},)"
        R"("stats":{"downloads":7,"likes":3,"favourites":2}},)"
        R"({"id":"b","title":"B","category":"../..","thumbnailUrl":null},)"
        R"({"id":"../c","title":"C"}],"page":1})");
    CHECK_EQUAL(mods.size(), 2u);
    CHECK_EQUAL(mods[0].title, "A \"Board\"");
    CHECK_EQUAL(mods[0].version, "v1.2");
    CHECK_EQUAL(mods[0].types, "BX, Alpine");
    CHECK_EQUAL(mods[0].ports.size(), 2u);
    CHECK_EQUAL(mods[0].author, "Someone");
    CHECK_EQUAL(mods[0].pictures.size(), 2u);
    CHECK_EQUAL(mods[0].size, 5775696u);
    CHECK_EQUAL(mods[0].downloads, 7u);
    CHECK_EQUAL(mods[0].favourites, 2u);
    CHECK_EQUAL(mods[0].folder(), "boards");
    CHECK_EQUAL(mods[0].address(), "https://trickyhub.rebig-info.workers.dev/mod?id=a-board");
    CHECK(mods[1].pictures.empty());
    CHECK_EQUAL(mods[1].folder(), "");
    CHECK(modsFromAnswer("<html>").empty());
    CHECK(modsFromAnswer(R"({"mods":[{"id":"a","title":"cut o)").empty());
}

void readsTheGallery() {
    const auto pictures = galleryFromAnswer(
        R"({"pictures":[{"id":"aB_1-x","title":"Garibaldi","author":{"username":"Someone"},)"
        R"("smallImageUrl":"https://trickyhub.rebig-info.workers.dev/api/files/s.jpg"},)"
        R"({"id":"b","title":"Elsewhere","smallImageUrl":"https://example.com/s.jpg"}]})");
    CHECK_EQUAL(pictures.size(), 1u);
    CHECK_EQUAL(pictures[0].author, "Someone");
    CHECK_EQUAL(pictures[0].address(), "https://trickyhub.rebig-info.workers.dev/gallery?p=aB_1-x");
}

void searchesAndSortsMods() {
    std::vector<CommunityMod> mods(3);
    mods[0].title = "Kaori Board";
    mods[0].category = "Boards";
    mods[0].created = "2026-12-01";
    mods[0].downloads = 9;
    mods[1].title = "Mac Outfit";
    mods[1].category = "Outfits";
    mods[1].author = "SlawPro";
    mods[1].tags = {"Rescue"};
    mods[1].created = "2026-12-03";
    mods[2].title = "Garibaldi at night";
    mods[2].category = "Maps";
    mods[2].created = "2026-12-02";

    const auto all = chooseMods(mods, "", "", ModOrder::kNewest);
    CHECK_EQUAL(all.size(), 3u);
    CHECK_EQUAL(all[0].title, "Mac Outfit");
    CHECK_EQUAL(all[2].title, "Kaori Board");
    const auto mostDownloaded = chooseMods(mods, "", "", ModOrder::kDownloads);
    CHECK_EQUAL(mostDownloaded[0].title, "Kaori Board");
    CHECK_EQUAL(chooseMods(mods, "maps", "", ModOrder::kNewest).size(), 1u);
    CHECK_EQUAL(chooseMods(mods, "", "RESCUE slaw", ModOrder::kNewest).size(), 1u);
    CHECK(chooseMods(mods, "boards", "rescue", ModOrder::kNewest).empty());
}

void writesForPeople() {
    CHECK_EQUAL(sizeText(38850462), "37.1 MB");
    CHECK_EQUAL(sizeText(92857), "91 KB");
    CHECK_EQUAL(shortDate("2026-12-23T03:25:13Z"), "23 Dec 2026");
    CHECK_EQUAL(shortDate(""), "");
    CHECK_EQUAL(shortened("one two three", 9), "one two...");
    CHECK_EQUAL(shortened("one\r\n two", 9), "one two");
}

int main() {
    RUN_TEST(readsCreators);
    RUN_TEST(theShippedFileIsRight);
    RUN_TEST(readsVideosAboutTheGame);
    RUN_TEST(knowsShorts);
    RUN_TEST(showsNewestVideosFirstWithoutRepeats);
    RUN_TEST(readsMods);
    RUN_TEST(readsTheGallery);
    RUN_TEST(searchesAndSortsMods);
    RUN_TEST(writesForPeople);
    return simple_test::finish();
}
