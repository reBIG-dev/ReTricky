#include "whats_new.h"

#include "simple_test.h"

using namespace retricky::launcher;

void readsEveryPart() {
    const WhatsNew news = whatsNewFromText("# A note\r\n"
                                           "Title = ReTricky = fun\r\n"
                                           "Date = Today\r\n"
                                           "Notes = https://notes.example\r\n"
                                           "\r\n"
                                           "- First\r\n"
                                           "-Second - with a dash\r\n"
                                           "[ Graphics ]\r\n"
                                           "- Third\r\n");
    CHECK_EQUAL(news.title, "ReTricky = fun");
    CHECK_EQUAL(news.date, "Today");
    CHECK_EQUAL(news.notesAddress, "https://notes.example");
    CHECK_EQUAL(news.sections.size(), 2u);
    CHECK_EQUAL(news.sections[0].heading, "");
    CHECK_EQUAL(news.sections[0].points.size(), 2u);
    CHECK_EQUAL(news.sections[0].points[0].text, "First");
    CHECK_EQUAL(news.sections[0].points[1].text, "Second - with a dash");
    CHECK_EQUAL(news.sections[1].heading, "Graphics");
    CHECK_EQUAL(news.sections[1].points.size(), 1u);
    CHECK_EQUAL(news.sections[1].points[0].text, "Third");
}

void leavesOutWhatIsNotThere() {
    const WhatsNew news = whatsNewFromText("# Notes = https://notes.example\nNotes = C:/notes\n");
    CHECK(news.title.empty());
    CHECK(news.date.empty());
    CHECK(news.notesAddress.empty());
    CHECK(news.sections.empty());
    CHECK(readWhatsNew("no-such-file.txt").title.empty());
}

int main() {
    RUN_TEST(readsEveryPart);
    RUN_TEST(leavesOutWhatIsNotThere);
    return simple_test::finish();
}
