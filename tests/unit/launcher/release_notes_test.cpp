#include "release_notes.h"

#include "simple_test.h"

#include <string>
#include <vector>

using namespace retricky::launcher;

namespace {

// The words of a single line of Markdown.
std::string plain(const std::string& line) {
    const std::vector<WhatsNew::Section> sections = sectionsFromMarkdown(line);
    return sections.empty() ? "" : sections[0].points[0].text;
}

} // namespace

void readsHeadingsListsAndParagraphs() {
    const auto sections = sectionsFromMarkdown("Hello.\r\n"
                                               "\r\n"
                                               "## Download: **now** ##\r\n"
                                               "**First line.**\r\n"
                                               "Second line.\r\n"
                                               "1. Unpack\r\n"
                                               "   all of it.\r\n"
                                               "2. Start\r\n"
                                               "---\r\n"
                                               "### New\r\n"
                                               "- One\r\n"
                                               "  - Two\r\n"
                                               "* Three\r\n");
    CHECK_EQUAL(sections.size(), 3u);
    CHECK_EQUAL(sections[0].heading, "");
    CHECK_EQUAL(sections[0].points[0].text, "Hello.");

    CHECK_EQUAL(sections[1].heading, "Download: now");
    CHECK_EQUAL(sections[1].points.size(), 4u);
    CHECK_EQUAL(sections[1].points[0].mark, "");
    CHECK_EQUAL(sections[1].points[0].text, "First line.");
    CHECK_EQUAL(sections[1].points[1].text, "Second line.");
    CHECK_EQUAL(sections[1].points[2].mark, "1.");
    CHECK_EQUAL(sections[1].points[2].text, "Unpack all of it.");
    CHECK_EQUAL(sections[1].points[3].mark, "2.");

    CHECK_EQUAL(sections[2].points.size(), 3u);
    CHECK_EQUAL(sections[2].points[1].mark, WhatsNew::kBullet);
    CHECK_EQUAL(sections[2].points[1].text, "Two");
}

void keepsOnlyTheWords() {
    CHECK_EQUAL(plain("Get **`ReTricky-1.0-windows-x64.zip`** below."),
                "Get ReTricky-1.0-windows-x64.zip below.");
    CHECK_EQUAL(plain("See [the **site**](https://site.example/a_b)."), "See the site.");
    CHECK_EQUAL(plain("- *One* and _two_, ~~three~~"), "One and two, three");
    CHECK_EQUAL(plain("2 * 3 in snake_case_name"), "2 * 3 in snake_case_name");
    CHECK_EQUAL(plain("`a_b *c*` and \\*d\\*"), "a_b *c* and *d*");
    CHECK_EQUAL(plain("A<br>B <https://site.example> 1 < 2"), "AB <https://site.example> 1 < 2");
    CHECK_EQUAL(plain("[not a link] ![picture](a.png)"), "[not a link]");
}

void leavesOutWhatCannotBeShown() {
    CHECK(sectionsFromMarkdown("").empty());
    CHECK(sectionsFromMarkdown("![picture](a.png)\n\n<!-- a\nnote -->\n<!-- open").empty());
}

void splitsPartsHigherThanTheBox() {
    std::string text = "## Long\n";
    for (int i = 0; i < 20; ++i) {
        text += "- A point\n";
    }
    const auto sections = sectionsFromMarkdown(text);
    CHECK_EQUAL(sections.size(), 3u);
    CHECK_EQUAL(sections[0].heading, "Long");
    CHECK_EQUAL(sections[0].points.size(), 9u);
    CHECK_EQUAL(sections[1].heading, "");
    CHECK_EQUAL(sections[2].points.size(), 2u);
}

void fillsTheBox() {
    Release release;
    release.version = parseVersion("v1.1").value();
    release.published = "2027-01-05T10:00:00Z";
    release.page = "https://github.example/v1.1";
    CHECK(whatsNewFromRelease(release).title.empty()); // No notes: nothing to show.

    release.notes = "- A fix";
    WhatsNew news = whatsNewFromRelease(release);
    CHECK_EQUAL(news.title, "ReTricky 1.1");
    CHECK_EQUAL(news.date, "5 January 2027");
    CHECK_EQUAL(news.notesAddress, "https://github.example/v1.1");

    release.name = "ReTricky 1.1 (Hotfix)";
    release.published = "soon";
    release.page = "file:///C:/program.exe";
    news = whatsNewFromRelease(release);
    CHECK_EQUAL(news.title, "ReTricky 1.1 (Hotfix)");
    CHECK_EQUAL(news.date, "");
    CHECK_EQUAL(news.notesAddress, "");
}

int main() {
    RUN_TEST(readsHeadingsListsAndParagraphs);
    RUN_TEST(keepsOnlyTheWords);
    RUN_TEST(leavesOutWhatCannotBeShown);
    RUN_TEST(splitsPartsHigherThanTheBox);
    RUN_TEST(fillsTheBox);
    return simple_test::finish();
}
