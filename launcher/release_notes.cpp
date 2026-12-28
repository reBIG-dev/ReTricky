#include "release_notes.h"

#include "trimmed.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>
#include <string_view>

namespace retricky::launcher {

namespace {

// About how many letters fit on a line of the box, and how many such lines a part
// may have. With keys or a controller the box scrolls from part to part, so a part
// that is higher than the box could not be read to its end.
constexpr std::size_t kLettersInLine = 52;
constexpr std::size_t kLinesInPart = 9;

bool isDigit(char letter) {
    return letter >= '0' && letter <= '9';
}

bool isLetterOrDigit(char letter) {
    // Letters such as é are bytes above 127.
    const auto byte = static_cast<unsigned char>(letter);
    return byte > 127 || std::isalnum(byte) != 0;
}

bool startsWith(std::string_view text, std::string_view beginning) {
    return text.substr(0, beginning.size()) == beginning;
}

// A link or picture, such as [words](address), at the start of the text.
struct Link {
    std::string_view words;
    std::size_t length = 0; // Of all of it, or 0 if there is no link here.
};

Link linkAt(std::string_view text) {
    const std::size_t middle = text.find("](");
    if (!startsWith(text, "[") || middle == std::string_view::npos) {
        return {};
    }

    const std::size_t end = text.find(')', middle);
    const std::string_view words = text.substr(1, middle - 1);
    if (end == std::string_view::npos || words.find('[') != std::string_view::npos) {
        return {};
    }
    return {words, end + 1};
}

// The length of an HTML tag at the start of the text, or of an address between
// < and >, which counts as 0: its words are shown.
std::size_t tagLength(std::string_view text) {
    const std::size_t end = text.find('>');
    if (text.size() < 2 || end == std::string_view::npos) {
        return 0;
    }

    const bool isTag = text[1] == '/' || std::isalpha(static_cast<unsigned char>(text[1])) != 0;
    const bool isAddress = text.substr(0, end).find("://") != std::string_view::npos &&
                           text.substr(0, end).find(' ') == std::string_view::npos;
    return isTag && !isAddress ? end + 1 : 0;
}

// The words of a line, without the marks for bold, links, code and so on.
std::string plainText(std::string_view line) {
    std::string text;
    bool inCode = false; // Between ` marks everything is kept as it is.
    std::size_t at = 0;
    while (at < line.size()) {
        const char letter = line[at];
        const std::string_view rest = line.substr(at);
        if (letter == '`') {
            inCode = !inCode;
            ++at;
            continue;
        }

        if (inCode) {
            text += letter;
            ++at;
            continue;
        }

        if (letter == '\\' && rest.size() > 1 &&
            std::ispunct(static_cast<unsigned char>(rest[1])) != 0) {
            text += rest[1]; // Written so that it is not taken for a mark.
            at += 2;
            continue;
        }

        if (startsWith(rest, "![")) {
            if (const Link picture = linkAt(rest.substr(1)); picture.length != 0) {
                at += 1 + picture.length;
                continue;
            }
        }

        if (const Link link = linkAt(rest); link.length != 0) {
            text += plainText(link.words);
            at += link.length;
            continue;
        }

        if (letter == '<') {
            if (const std::size_t length = tagLength(rest); length != 0) {
                at += length;
                continue;
            }
        }

        if (startsWith(rest, "**") || startsWith(rest, "__") || startsWith(rest, "~~")) {
            at += 2;
            continue;
        }

        // A single * or _ is a mark at the edge of a word: 2 * 3 and a_b are not.
        if (letter == '*' || letter == '_') {
            const bool wordBefore = at > 0 && isLetterOrDigit(line[at - 1]);
            const bool spaceBefore = at == 0 || line[at - 1] == ' ';
            const bool spaceAfter = rest.size() == 1 || rest[1] == ' ';
            const bool insideWord = wordBefore && !spaceAfter && isLetterOrDigit(rest[1]);
            if (!insideWord && !(spaceBefore && spaceAfter)) {
                ++at;
                continue;
            }
        }

        text += letter;
        ++at;
    }

    return std::string(trimmed(text));
}

// Takes the HTML comments out: notes to whoever writes the release.
std::string withoutComments(std::string text) {
    std::size_t start = text.find("<!--");
    while (start != std::string::npos) {
        const std::size_t end = text.find("-->", start);
        text.erase(start, end == std::string::npos ? end : end + 3 - start);
        start = text.find("<!--", start);
    }
    return text;
}

// Whether the line only draws a line: ---, *** or ___.
bool isRule(std::string_view line) {
    return line.size() >= 3 && (line[0] == '-' || line[0] == '*' || line[0] == '_') &&
           line.find_first_not_of(std::string{line[0], ' '}) == std::string_view::npos;
}

// The number of a line of a numbered list, such as "2.", or "".
std::string_view listNumber(std::string_view line) {
    std::size_t digits = 0;
    while (digits < line.size() && isDigit(line[digits])) {
        ++digits;
    }

    const bool isNumber = digits > 0 && digits <= 3 && digits + 1 < line.size() &&
                          (line[digits] == '.' || line[digits] == ')') && line[digits + 1] == ' ';
    return isNumber ? line.substr(0, digits + 1) : std::string_view{};
}

// The words of a heading such as "## Fixes", or "" if the line is none.
std::string headingText(std::string_view line) {
    const std::size_t marks = line.find_first_not_of('#');
    if (marks == 0 || marks == std::string_view::npos || marks > 6 || line[marks] != ' ') {
        return "";
    }

    std::string_view words = trimmed(line.substr(marks));
    while (!words.empty() && words.back() == '#') {
        words.remove_suffix(1);
    }
    return plainText(words);
}

std::size_t linesFor(const WhatsNew::Point& point) {
    return 1 + point.text.size() / kLettersInLine;
}

// Splits a part that is higher than the box. The later pieces have no heading.
void addInPieces(const WhatsNew::Section& section, std::vector<WhatsNew::Section>& sections) {
    sections.push_back({section.heading, {}});
    std::size_t lines = 0;
    for (const WhatsNew::Point& point : section.points) {
        lines += linesFor(point);
        if (lines > kLinesInPart && !sections.back().points.empty()) {
            sections.emplace_back();
            lines = linesFor(point);
        }
        sections.back().points.push_back(point);
    }
}

// "2026-12-28T23:06:22Z" as "28 December 2026", or "" if it is no such time.
std::string dateText(const std::string& time) {
    static constexpr const char* kMonths[] = {"January",   "February", "March",    "April",
                                              "May",       "June",     "July",     "August",
                                              "September", "October",  "November", "December"};
    if (time.size() < 10 || time[4] != '-' || time[7] != '-') {
        return "";
    }

    const int month = std::atoi(time.substr(5, 2).c_str());
    const int day = std::atoi(time.substr(8, 2).c_str());
    if (month < 1 || month > 12 || day < 1 || day > 31) {
        return "";
    }
    return std::to_string(day) + " " + kMonths[month - 1] + " " + time.substr(0, 4);
}

} // namespace

std::vector<WhatsNew::Section> sectionsFromMarkdown(const std::string& markdown) {
    std::vector<WhatsNew::Section> parts(1); // What comes before the first heading.
    std::istringstream lines(withoutComments(markdown));
    std::string line;
    bool afterPoint = false; // An indented line then belongs to that point.
    while (std::getline(lines, line)) {
        const std::string_view content = trimmed(line);
        const bool indented = !line.empty() && (line[0] == ' ' || line[0] == '\t');
        const bool belongsToPoint = afterPoint && indented;
        afterPoint = false;
        if (content.empty() || isRule(content) || startsWith(content, "```")) {
            continue;
        }

        if (std::string heading = headingText(content); !heading.empty()) {
            parts.push_back({std::move(heading), {}});
            continue;
        }

        std::vector<WhatsNew::Point>& points = parts.back().points;
        WhatsNew::Point point;
        const std::string_view number = listNumber(content);
        if (startsWith(content, "- ") || startsWith(content, "* ") || startsWith(content, "+ ")) {
            point = {WhatsNew::kBullet, plainText(content.substr(2))};
        } else if (!number.empty()) {
            point = {std::string(number), plainText(content.substr(number.size()))};
        } else {
            const bool quoted = content.front() == '>';
            point = {"", plainText(quoted ? content.substr(1) : content)};
        }

        if (point.text.empty()) {
            continue; // Such as a picture.
        }

        afterPoint = belongsToPoint || !point.mark.empty();
        if (belongsToPoint && point.mark.empty()) {
            points.back().text += " " + point.text;
        } else {
            points.push_back(std::move(point));
        }
    }

    std::vector<WhatsNew::Section> sections;
    for (const WhatsNew::Section& part : parts) {
        if (!part.heading.empty() || !part.points.empty()) {
            addInPieces(part, sections);
        }
    }
    return sections;
}

WhatsNew whatsNewFromRelease(const Release& release) {
    WhatsNew news;
    news.sections = sectionsFromMarkdown(release.notes);
    if (news.sections.empty()) {
        return news;
    }

    news.title = release.name.empty() ? "ReTricky " + versionText(release.version) : release.name;
    news.date = dateText(release.published);
    if (startsWith(release.page, "https://")) {
        news.notesAddress = release.page; // Only web pages: the system opens it.
    }
    return news;
}

} // namespace retricky::launcher
