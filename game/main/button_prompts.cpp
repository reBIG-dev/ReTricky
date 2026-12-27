// See button_prompts.h.

#include "button_prompts.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace button_prompts {

namespace {

// All in the game's pixels.
// How large a button is shown: as large as a square with these sides, whatever
// its shape. Triggers were a little larger than Square in the game as well.
constexpr float kButtonSize = 18.0f;
constexpr float kShoulderSize = 21.0f;
constexpr float kGap = 5.0f;            // Beside a button.
constexpr float kGapInText = 7.0f;      // Between a button and a line of text.
constexpr float kLineOfText = 20.0f;    // Wider than one letter; "TO" and "540" are loose letters.
constexpr float kFurthestApart = 24.0f; // Two pieces of one row.
constexpr float kSameHeight = 8.0f;
constexpr float kFurthestShadow = 3.0f;
// For the lines of a list with a button beside each.
constexpr float kSameEdge = 3.0f;       // Where their texts end.
constexpr float kFurthestBelow = 30.0f; // From one line to the next.

float middleX(const Piece& piece) {
    return (piece.left + piece.right) / 2;
}

float middleY(const Piece& piece) {
    return (piece.top + piece.bottom) / 2;
}

float widthOf(const Piece& piece) {
    return piece.right - piece.left;
}

bool isLetters(const Piece& piece) {
    return piece.kind == Piece::Kind::kLetters;
}

bool isButton(const Piece& piece) {
    return piece.kind == Piece::Kind::kButton || piece.kind == Piece::Kind::kShoulder;
}

bool isLineOfText(const Piece& piece) {
    return isLetters(piece) && widthOf(piece) >= kLineOfText;
}

// The game draws text twice: in black, a little to the right and down, and then
// in its colour.
bool isShadowOf(const Piece& shadow, const Piece& text) {
    const float right = shadow.left - text.left;
    const float down = shadow.top - text.top;
    return isLetters(shadow) && isLetters(text) &&
           std::abs(widthOf(shadow) - widthOf(text)) < 0.5f && right > 0.5f &&
           right < kFurthestShadow && down > 0.5f && down < kFurthestShadow;
}

// A piece of a row, with its shadow if it has one.
struct Member {
    std::size_t piece;
    std::vector<std::size_t> shadows;
};
using Row = std::vector<Member>; // From left to right.

// Whether a row is a prompt to space anew. A text with one button has room enough;
// only a shoulder button may have come out too small there.
bool isPrompt(const Row& row, const std::vector<Piece>& pieces) {
    const auto has = [&](auto&& what) {
        return std::ranges::any_of(
            row, [&](const Member& member) { return what(pieces[member.piece]); });
    };
    const auto isShoulder = [](const Piece& piece) { return piece.kind == Piece::Kind::kShoulder; };
    const auto isFace = [](const Piece& piece) { return piece.kind == Piece::Kind::kButton; };
    return has(isShoulder) || (has(isFace) && row.size() > (has(isLineOfText) ? 2u : 1u));
}

// All pieces, by the rows they are in.
std::vector<Row> findRows(const std::vector<Piece>& pieces) {
    std::vector<Member> members;
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        const bool shadow = std::ranges::any_of(
            pieces, [&](const Piece& text) { return isShadowOf(pieces[i], text); });
        if (shadow) {
            continue;
        }

        Member member = {i, {}};
        for (std::size_t j = 0; j < pieces.size(); ++j) {
            if (isShadowOf(pieces[j], pieces[i])) {
                member.shadows.push_back(j);
            }
        }

        members.push_back(member);
    }

    std::ranges::stable_sort(members, {},
                             [&](const Member& member) { return middleX(pieces[member.piece]); });

    std::vector<Row> rows;
    for (const Member& member : members) {
        const Piece& piece = pieces[member.piece];
        const auto row = std::ranges::find_if(rows, [&](const Row& candidate) {
            const Piece& last = pieces[candidate.back().piece];
            return std::abs(middleY(last) - middleY(piece)) <= kSameHeight &&
                   std::abs(piece.left - last.right) <= kFurthestApart;
        });
        if (row != rows.end()) {
            row->push_back(member);
        } else {
            rows.push_back({member});
        }
    }
    return rows;
}

float zoomFor(const Piece& piece) {
    const float area = widthOf(piece) * (piece.bottom - piece.top);
    if (!isButton(piece) || area <= 0) {
        return 1.0f;
    }
    const bool shoulder = piece.kind == Piece::Kind::kShoulder;
    return (shoulder ? kShoulderSize : kButtonSize) / std::sqrt(area);
}

// The height the buttons of a row are shown at: level with its text, or, if it has
// only loose letters, at the middle of the buttons, taken together, as the small
// ones are a little higher up than the others.
float heightForButtons(const Row& row, const std::vector<Piece>& pieces) {
    const bool text = std::ranges::any_of(
        row, [&](const Member& member) { return isLineOfText(pieces[member.piece]); });
    float sum = 0;
    float count = 0;
    for (const Member& member : row) {
        const Piece& piece = pieces[member.piece];
        if (text ? isLineOfText(piece) : isButton(piece)) {
            sum += middleY(pieces[member.piece]);
            ++count;
        }
    }
    return sum / count;
}

float gapBetween(const Piece& left, const Piece& right) {
    if (isLetters(left) && isLetters(right)) {
        return right.left - left.right; // As the game has them.
    }
    return isLineOfText(left) || isLineOfText(right) ? kGapInText : kGap;
}

// A text and the button beside it, such as "select" in a menu.
struct TextWithButton {
    std::size_t text;
    std::size_t button;
    bool buttonOnTheRight;
    float textEnd; // The end the button is at.
};

// The texts of a row, if each has one button beside it: a line of text with a button,
// or answers with a button before each, as in "Are you sure?".
std::vector<TextWithButton> textsWithButtons(const Row& row, const std::vector<Piece>& pieces) {
    const bool hasLine = std::ranges::any_of(
        row, [&](const Member& member) { return isLineOfText(pieces[member.piece]); });
    if (!hasLine || row.size() % 2 != 0) {
        return {};
    }

    const bool textFirst = isLetters(pieces[row.front().piece]);
    if (textFirst && row.size() > 2) {
        return {}; // A sentence with buttons in it.
    }

    std::vector<TextWithButton> found;
    for (std::size_t i = 0; i < row.size(); i += 2) {
        const std::size_t text = row[textFirst ? i : i + 1].piece;
        const std::size_t button = row[textFirst ? i + 1 : i].piece;
        if (!isLetters(pieces[text]) || isLetters(pieces[button])) {
            return {};
        }

        found.push_back(
            {text, button, textFirst, textFirst ? pieces[text].right : pieces[text].left});
    }

    return found;
}

// Puts the buttons of a list level with their texts and below each other.
void alignList(const std::vector<TextWithButton>& list, const std::vector<Piece>& pieces,
               std::vector<Change>& changes) {
    const bool onTheRight = list.front().buttonOnTheRight;
    float textEnd = list.front().textEnd;
    float widest = 0;
    for (const TextWithButton& line : list) {
        textEnd = onTheRight ? std::max(textEnd, line.textEnd) : std::min(textEnd, line.textEnd);
        widest = std::max(widest, widthOf(pieces[line.button]));
    }
    const float away = kGapInText + widest / 2;
    const float column = onTheRight ? textEnd + away : textEnd - away;
    for (const TextWithButton& line : list) {
        changes[line.button].moveX = column - middleX(pieces[line.button]);
        changes[line.button].moveY = middleY(pieces[line.text]) - middleY(pieces[line.button]);
    }
}

// The same for all lines of text with a button, once it is known which belong to
// one list. They come in any order.
void alignLists(std::vector<TextWithButton> lines, const std::vector<Piece>& pieces,
                std::vector<Change>& changes) {
    std::ranges::stable_sort(
        lines, {}, [&](const TextWithButton& line) { return middleY(pieces[line.text]); });
    std::vector<std::vector<TextWithButton>> lists;

    for (const TextWithButton& line : lines) {
        const auto list = std::ranges::find_if(lists, [&](const auto& candidate) {
            const TextWithButton& above = candidate.back();
            return above.buttonOnTheRight == line.buttonOnTheRight &&
                   std::abs(above.textEnd - line.textEnd) <= kSameEdge &&
                   middleY(pieces[line.text]) - middleY(pieces[above.text]) <= kFurthestBelow;
        });

        if (list != lists.end()) {
            list->push_back(line);
        } else {
            lists.push_back({line});
        }
    }

    for (const auto& list : lists) {
        alignList(list, pieces, changes);
    }
}

} // namespace

std::vector<std::size_t> buttonsOfMenus(const std::vector<Piece>& pieces) {
    std::vector<std::size_t> buttons;
    for (const Row& row : findRows(pieces)) {
        for (const TextWithButton& line : textsWithButtons(row, pieces)) {
            // The menus over a race have the button before the text, always.
            if (!line.buttonOnTheRight || !pieces[line.button].inRace) {
                buttons.push_back(line.button);
            }
        }
    }
    return buttons;
}

std::vector<Change> arrange(const std::vector<Piece>& pieces) {
    std::vector<Change> changes(pieces.size());
    std::vector<TextWithButton> lines;
    for (const Row& row : findRows(pieces)) {
        const bool shoulder = std::ranges::any_of(row, [&](const Member& member) {
            return pieces[member.piece].kind == Piece::Kind::kShoulder;
        });

        if (const auto found = textsWithButtons(row, pieces); !found.empty() && !shoulder) {
            lines.insert(lines.end(), found.begin(), found.end());
            continue;
        }

        if (!isPrompt(row, pieces)) {
            continue;
        }

        // Where the middle of each piece goes, if the row starts at 0.
        std::vector<float> middles;
        float end = 0;
        const Piece* before = nullptr;
        for (const Member& member : row) {
            const Piece& piece = pieces[member.piece];
            const float zoom = zoomFor(piece);
            const float width = widthOf(piece) * zoom;
            end += before != nullptr ? gapBetween(*before, piece) : 0.0f;
            middles.push_back(end + width / 2);
            end += width;
            before = &piece;
            changes[member.piece].zoom = zoom;

            if (isButton(piece)) {
                changes[member.piece].moveY = heightForButtons(row, pieces) - middleY(piece);
            }
        }

        // A line of text keeps its left end, any other row its middle.
        const Piece& first = pieces[row.front().piece];
        const Piece& last = pieces[row.back().piece];
        const bool text = std::ranges::any_of(
            row, [&](const Member& member) { return isLineOfText(pieces[member.piece]); });

        const float start = text ? first.left : (first.left + last.right) / 2 - end / 2;
        for (std::size_t i = 0; i < row.size(); ++i) {
            const float move = start + middles[i] - middleX(pieces[row[i].piece]);
            changes[row[i].piece].moveX = move;
            for (const std::size_t shadow : row[i].shadows) {
                changes[shadow].moveX = move;
            }
        }
    }

    alignLists(std::move(lines), pieces, changes);
    return changes;
}

} // namespace button_prompts
