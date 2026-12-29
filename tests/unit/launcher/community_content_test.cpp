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
    CHECK_EQUAL(creators[0].address(), "https://www.youtube.com/channel/UC_abc-1");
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
    CHECK_EQUAL(videos[0].date, "28 December 2026");
    CHECK_EQUAL(videos[1].id, "ccccccccccc");
    CHECK(videosFromFeed("").empty());
    CHECK(videosFromFeed("<entry><title>SSX").empty());
}

void choosesNewestFirstWithoutRepeats() {
    const std::vector<CommunityVideo> newest = {{"1", "SSX LIVE!", "", ""},
                                                {"2", "SSX live", "", ""}};
    const std::vector<CommunityVideo> others = {
        {"1", "Other title", "", ""}, {"3", "SSX trick", "", ""}, {"4", "SSX more", "", ""}};
    const auto chosen = chooseVideos(newest, others, 2);
    CHECK_EQUAL(chosen.size(), 2u);
    CHECK_EQUAL(chosen[0].id, "1");
    CHECK_EQUAL(chosen[1].id, "3");
}

void readsMods() {
    const auto mods = modsFromAnswer(
        R"({"mods":[{"id":"a-board","title":"A \"Board\"","author":{"username":"Someone"},)"
        R"("thumbnailUrl":"https://trickyhub.rebig-info.workers.dev/api/a.png"},)"
        R"({"id":"b","title":"B","author":{"username":"Else"},"thumbnailUrl":"http://x/y.png"},)"
        R"({"id":"../c","title":"C","author":{"username":"Bad"},"thumbnailUrl":null}],"page":1})");
    CHECK_EQUAL(mods.size(), 2u);
    CHECK_EQUAL(mods[0].title, "A \"Board\"");
    CHECK_EQUAL(mods[0].author, "Someone");
    CHECK_EQUAL(mods[0].address(), "https://trickyhub.rebig-info.workers.dev/mod?id=a-board");
    CHECK(!mods[0].pictureAddress.empty());
    CHECK_EQUAL(mods[1].pictureAddress, "");
    CHECK(modsFromAnswer("<html>").empty());
}

int main() {
    RUN_TEST(readsCreators);
    RUN_TEST(theShippedFileIsRight);
    RUN_TEST(readsVideosAboutTheGame);
    RUN_TEST(choosesNewestFirstWithoutRepeats);
    RUN_TEST(readsMods);
    return simple_test::finish();
}
