#include "menu_list.h"

#include "simple_test.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

using game_window::Vertex;
using menu_list::firstShown;
using menu_list::layOut;
using menu_list::Line;

namespace {

std::vector<std::vector<Vertex>> drawn;

} // namespace

// Stands in for the window.
void game_window::drawTriangles(const DrawSettings&, std::vector<Vertex> triangles) {
    drawn.push_back(std::move(triangles));
}

namespace {

// Two letters, 10 and 20 wide, on a picture of 100 x 100.
game_pictures::Font makeFont() {
    game_pictures::Font font;
    font.pictureSize = 100;
    game_pictures::Letter a;
    a.character = 'a';
    a.width = 10;
    a.height = 30;
    a.advance = 10;
    game_pictures::Letter b = a;
    b.character = 'b';
    b.x = 50;
    b.width = b.advance = 20;
    font.letters = {a, b};
    return font;
}

void showsTheMarkedTitle() {
    CHECK_EQUAL(firstShown(0, 0, 3), 0);
    CHECK_EQUAL(firstShown(0, 2, 3), 0);

    // Down to the seventh of nine, back up, and round to the last.
    CHECK_EQUAL(firstShown(0, 5, 9), 0);
    CHECK_EQUAL(firstShown(0, 6, 9), 1);
    CHECK_EQUAL(firstShown(1, 1, 9), 1);
    CHECK_EQUAL(firstShown(1, 0, 9), 0);
    CHECK_EQUAL(firstShown(0, 8, 9), 3);

    // With room for fewer.
    CHECK_EQUAL(firstShown(0, 2, 3, 2), 1);
}

void textIsInTheMiddle() {
    const std::vector<Vertex> triangles =
        layOut(makeFont(), "a?b", {.middle = 100, .top = 50, .letterSize = 2, .colour = 7});
    CHECK_EQUAL(triangles.size(), std::size_t{12}); // The font has no question mark.
    if (triangles.size() != 12) {
        return;
    }

    // 60 pixels wide at this size.
    CHECK_EQUAL(triangles[0].x, 70.0f);
    CHECK_EQUAL(triangles[0].y, 50.0f);
    CHECK_EQUAL(triangles[8].x, 130.0f);
    CHECK_EQUAL(triangles[8].y, 110.0f);
    CHECK_EQUAL(triangles[8].texture[0].u, 0.7f);
    CHECK_EQUAL(triangles[8].colour, 7u);
}

void notesGetSmallerThenBreak() {
    // Between 38 and 554 across, and from the bottom up: 0.7 and at least 0.45 of the size.
    const std::string fits(53, 'a');
    const std::string small(80, 'a');
    const std::string broken = std::string(70, 'a') + " " + std::string(60, 'a');
    const auto lines = menu_list::layOutNotes(makeFont(), {"", fits, small, broken + " b"}, 1.0f);
    CHECK_EQUAL(lines.size(), std::size_t{4});
    if (lines.size() != 4) {
        return;
    }

    CHECK_EQUAL(lines[0].letterSize, 0.7f);
    CHECK_EQUAL(lines[1].text, small);
    CHECK(lines[1].letterSize < 0.7f && lines[1].letterSize > 0.6f);
    CHECK_EQUAL(lines[2].text, std::string(70, 'a'));
    CHECK_EQUAL(lines[3].text, std::string(60, 'a') + " b");
    for (std::size_t i = 1; i < lines.size(); ++i) {
        CHECK(lines[i].top > lines[i - 1].top);
    }
}

void onlyTheEndOfALongNoteIsCut() {
    std::string note = "ab";
    for (int i = 0; i < 100; ++i) {
        note += " aaaa";
    }
    const auto lines = menu_list::layOutNotes(makeFont(), {note}, 1.0f);
    CHECK_EQUAL(lines.size(), std::size_t{3});
    if (lines.size() != 3) {
        return;
    }
    // makeFont's space has no width, so 1146 pixels are 28 words of 40.
    CHECK_EQUAL(lines[0].text.size(), std::size_t{2 + 27 * 5});
    CHECK_EQUAL(lines[1].text.size(), std::size_t{28 * 5 - 1});
    CHECK(!lines[0].text.ends_with(".") && !lines[1].text.ends_with("."));
    CHECK(lines[2].text.ends_with("..."));
}

void notesTakeTheRoomOfTitles() {
    CHECK_EQUAL(menu_list::rowsAbove({}, 5), 5);
    const auto lines = menu_list::layOutNotes(makeFont(), {"a", "b"}, 1.0f);
    CHECK(menu_list::rowsAbove(lines, 6) < 6);
    CHECK(menu_list::rowsAbove(lines, 6) >= 4);
}

void drawsTheListLarger() {
    menu_list::View view;
    view.titles = {"a", "b"};
    view.zoom = 1.5f;
    menu_list::draw(view, makeFont(), {});

    // The band and the titles, each title with its shadow. There are no pictures here.
    CHECK_EQUAL(drawn.size(), std::size_t{2});
    if (drawn.size() != 2) {
        return;
    }
    CHECK_EQUAL(drawn[0].front().y, 240.0f - (240.0f - 84.0f) * 1.5f);
    CHECK_EQUAL(drawn[1].size(), std::size_t{2 * 2 * 6});
}

} // namespace

int main() {
    RUN_TEST(showsTheMarkedTitle);
    RUN_TEST(textIsInTheMiddle);
    RUN_TEST(notesGetSmallerThenBreak);
    RUN_TEST(onlyTheEndOfALongNoteIsCut);
    RUN_TEST(notesTakeTheRoomOfTitles);
    RUN_TEST(drawsTheListLarger);
    return simple_test::finish();
}
