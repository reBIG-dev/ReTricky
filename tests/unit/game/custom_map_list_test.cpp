#include "custom_map_list.h"

#include "simple_test.h"

#include <utility>
#include <vector>

using custom_map_list::firstShown;
using custom_map_list::layOut;
using custom_map_list::Line;
using game_window::Vertex;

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

void showsTheMarkedMap() {
    CHECK_EQUAL(firstShown(0, 0, 3), 0);
    CHECK_EQUAL(firstShown(0, 2, 3), 0);

    // Down to the seventh of nine, back up, and round to the last.
    CHECK_EQUAL(firstShown(0, 5, 9), 0);
    CHECK_EQUAL(firstShown(0, 6, 9), 1);
    CHECK_EQUAL(firstShown(1, 1, 9), 1);
    CHECK_EQUAL(firstShown(1, 0, 9), 0);
    CHECK_EQUAL(firstShown(0, 8, 9), 3);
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

void drawsTheListLarger() {
    custom_map_list::View view;
    view.titles = {"a", "b"};
    view.zoom = 1.5f;
    custom_map_list::draw(view, makeFont(), {});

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
    RUN_TEST(showsTheMarkedMap);
    RUN_TEST(textIsInTheMiddle);
    RUN_TEST(drawsTheListLarger);
    return simple_test::finish();
}
