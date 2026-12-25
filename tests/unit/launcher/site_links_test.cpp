#include "site_links.h"

#include "simple_test.h"

#include <filesystem>
#include <fstream>

using namespace retricky::launcher;

void readsNameAddressAndPicture() {
    const auto links =
        siteLinksFromText("# A note\n"
                          "TrickyHUB Website = https://hub.example/?a=b | hub.png\r\n"
                          "Plain = https://plain.example\n");
    CHECK_EQUAL(links.size(), 2u);
    CHECK_EQUAL(links[0].name, "TrickyHUB Website");
    CHECK_EQUAL(links[0].address, "https://hub.example/?a=b");
    CHECK_EQUAL(links[0].icon, "hub.png");
    CHECK_EQUAL(links[1].address, "https://plain.example");
    CHECK_EQUAL(links[1].icon, "");
}

void readsLogoOnly() {
    const auto links = siteLinksFromText("A = https://a.example | a.png | logo only\n"
                                         "B = https://b.example | b.png | something else\n");
    CHECK_EQUAL(links.size(), 2u);
    CHECK_EQUAL(links[0].icon, "a.png");
    CHECK(links[0].logoOnly);
    CHECK_EQUAL(links[1].icon, "b.png");
    CHECK(!links[1].logoOnly);
}

void skipsWhatIsNotAWebPage() {
    CHECK(siteLinksFromText("A = file:///C:/x | a.png\nB\n# C = https://c.example\n").empty());
}

void leavesOutPicturesThatAreNotThere() {
    const auto folder = std::filesystem::temp_directory_path() / "retricky-site-links-test";
    std::filesystem::create_directories(folder / "icons");
    std::ofstream(folder / "links.txt") << "A = https://a.example | a.png\n"
                                           "B = https://b.example | missing.png | logo only\n"
                                           "C = https://c.example\n";
    std::ofstream(folder / "icons" / "a.png") << "picture";
    const auto links = readSiteLinks(folder / "links.txt");
    CHECK_EQUAL(links.size(), 3u);
    CHECK_EQUAL(links[0].icon, "icons/a.png");
    CHECK_EQUAL(links[1].icon, "");
    CHECK(!links[1].logoOnly); // The name shows instead.
    CHECK_EQUAL(links[2].icon, "");
    std::filesystem::remove_all(folder);
}

int main() {
    RUN_TEST(readsNameAddressAndPicture);
    RUN_TEST(readsLogoOnly);
    RUN_TEST(skipsWhatIsNotAWebPage);
    RUN_TEST(leavesOutPicturesThatAreNotThere);
    return simple_test::finish();
}
