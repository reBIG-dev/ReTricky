#include "game_font.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>

namespace retricky::fonts {

namespace {

// ---- Reading the game's FNTF file ----

std::uint32_t read16(const std::vector<std::uint8_t>& bytes, std::size_t at) {
    return static_cast<std::uint32_t>(bytes[at] | (bytes[at + 1] << 8));
}

std::uint32_t read32(const std::vector<std::uint8_t>& bytes, std::size_t at) {
    return read16(bytes, at) | (read16(bytes, at + 2) << 16);
}

constexpr std::size_t kLetterSize = 12;
constexpr std::size_t kPictureHeaderSize = 16;

// ---- Writing a TrueType file ----

// Font units per pixel of the game's font.
constexpr int kUnitsPerPixel = 64;
// A pixel this strong (of 15) or more is part of the letter.
constexpr std::uint8_t kDrawnFrom = 8;

// Bytes in TrueType's order: the most significant first.
class Bytes {
  public:
    void add8(std::uint32_t value) {
        data.push_back(static_cast<std::uint8_t>(value));
    }

    void add16(std::uint32_t value) {
        add8(value >> 8);
        add8(value);
    }

    void add16(int value) {
        add16(static_cast<std::uint32_t>(value) & 0xFFFF);
    }

    void add32(std::uint32_t value) {
        add16(value >> 16);
        add16(value & 0xFFFF);
    }

    void add64(std::uint64_t value) {
        add32(static_cast<std::uint32_t>(value >> 32));
        add32(static_cast<std::uint32_t>(value));
    }

    void padTo4() {
        while (data.size() % 4 != 0) {
            data.push_back(0);
        }
    }

    void set32(std::size_t at, std::uint32_t value) {
        for (int i = 0; i < 4; ++i) {
            data[at + static_cast<std::size_t>(i)] =
                static_cast<std::uint8_t>(value >> (24 - 8 * i));
        }
    }

    std::vector<std::uint8_t> data;
};

// The sum TrueType keeps for each table: its 32-bit words added up.
std::uint32_t checksum(const std::vector<std::uint8_t>& data) {
    std::uint32_t sum = 0;
    for (std::size_t i = 0; i < data.size(); i += 4) {
        std::uint32_t word = 0;
        for (std::size_t j = 0; j < 4; ++j) {
            word = (word << 8) | (i + j < data.size() ? data[i + j] : 0u);
        }
        sum += word;
    }
    return sum;
}

// A rectangle of drawn pixels, in font units (y upwards from the baseline).
struct Box {
    int left;
    int bottom;
    int right;
    int top;
};

// The line the letters sit on, in pixels: how far the baseline is below the
// top of the line (where the capitals end), and how far the lowest letter
// reaches below it.
struct Line {
    int aboveBaseline = 1;
    int belowBaseline = 1;
};

Line lineOf(const BitmapFont& font) {
    Line line;
    int lowest = 0;
    int capitalsEnd = 0;
    for (const BitmapLetter& letter : font.letters) {
        const int end = letter.top + letter.height;
        lowest = std::max(lowest, end);
        if (letter.character >= U'A' && letter.character <= U'Z') {
            capitalsEnd = std::max(capitalsEnd, end);
        }
    }
    line.aboveBaseline = std::max(1, capitalsEnd > 0 ? capitalsEnd : lowest);
    line.belowBaseline = std::max(1, lowest - line.aboveBaseline);
    return line;
}

// The letter's drawn pixels as boxes: one for each run of pixels along a row.
std::vector<Box> boxesOf(const BitmapLetter& letter, const Line& line) {
    std::vector<Box> boxes;
    for (int row = 0; row < letter.height; ++row) {
        const int top = (line.aboveBaseline - letter.top - row) * kUnitsPerPixel;
        int column = 0;
        while (column < letter.width) {
            auto drawn = [&](int x) {
                return letter.pixels[static_cast<std::size_t>(row * letter.width + x)] >=
                       kDrawnFrom;
            };

            if (!drawn(column)) {
                ++column;
                continue;
            }

            const int start = column;
            while (column < letter.width && drawn(column)) {
                ++column;
            }

            boxes.push_back({(letter.left + start) * kUnitsPerPixel, top - kUnitsPerPixel,
                             (letter.left + column) * kUnitsPerPixel, top});
        }
    }

    return boxes;
}

// One letter's outline ("glyf" entry): each box a contour of four corners,
// clockwise, all on the curve. An empty letter (a space) has no entry.
struct Outline {
    Bytes bytes;
    Box bounds{0, 0, 0, 0};
    int points = 0;
    int contours = 0;
};

Outline outlineOf(const std::vector<Box>& boxes) {
    Outline outline;
    if (boxes.empty()) {
        return outline;
    }
    Box& bounds = outline.bounds;
    bounds = boxes.front();
    for (const Box& box : boxes) {
        bounds.left = std::min(bounds.left, box.left);
        bounds.bottom = std::min(bounds.bottom, box.bottom);
        bounds.right = std::max(bounds.right, box.right);
        bounds.top = std::max(bounds.top, box.top);
    }
    outline.contours = static_cast<int>(boxes.size());
    outline.points = outline.contours * 4;

    Bytes& out = outline.bytes;
    out.add16(outline.contours);
    out.add16(bounds.left);
    out.add16(bounds.bottom);
    out.add16(bounds.right);
    out.add16(bounds.top);

    for (int contour = 0; contour < outline.contours; ++contour) {
        out.add16(contour * 4 + 3); // Its last point.
    }

    out.add16(0); // No instructions.
    for (int point = 0; point < outline.points; ++point) {
        out.add8(1); // On the curve; both coordinates as 16-bit steps.
    }

    // Corners: bottom left, top left, top right, bottom right (clockwise).
    std::vector<std::pair<int, int>> corners;
    for (const Box& box : boxes) {
        corners.push_back({box.left, box.bottom});
        corners.push_back({box.left, box.top});
        corners.push_back({box.right, box.top});
        corners.push_back({box.right, box.bottom});
    }

    // Each coordinate is written as the step from the one before.
    int previous = 0;
    for (const auto& corner : corners) {
        out.add16(corner.first - previous);
        previous = corner.first;
    }

    previous = 0;
    for (const auto& corner : corners) {
        out.add16(corner.second - previous);
        previous = corner.second;
    }

    out.padTo4();
    return outline;
}

// The character map ("cmap"): Windows Unicode, format 4, one range per
// character.
Bytes characterMap(const std::vector<char32_t>& characters) {
    // Format 4 holds characters up to U+FFFF, in order, ending with 0xFFFF.
    std::vector<std::pair<std::uint32_t, int>> ranges; // Character, glyph number.
    for (std::size_t i = 0; i < characters.size(); ++i) {
        if (characters[i] < 0xFFFF) {
            ranges.push_back({characters[i], static_cast<int>(i) + 1});
        }
    }

    std::sort(ranges.begin(), ranges.end());
    ranges.push_back({0xFFFF, 0});
    const int count = static_cast<int>(ranges.size());
    int searchRange = 2;
    int entrySelector = 0;
    while (searchRange * 2 <= count * 2) {
        searchRange *= 2;
        ++entrySelector;
    }

    Bytes table;
    table.add16(0); // Version.
    table.add16(1); // One subtable:
    table.add16(3); // Windows,
    table.add16(1); // Unicode (BMP),
    table.add32(12);
    const int length = 16 + 8 * count;
    table.add16(4);
    table.add16(length);
    table.add16(0); // Language.
    table.add16(count * 2);
    table.add16(searchRange);
    table.add16(entrySelector);
    table.add16(count * 2 - searchRange);

    for (const auto& range : ranges) {
        table.add16(range.first); // End.
    }

    table.add16(0);
    for (const auto& range : ranges) {
        table.add16(range.first); // Start.
    }

    for (const auto& range : ranges) {
        // The step from the character to its glyph number (0xFFFF maps to 0).
        table.add16(range.second == 0 ? 1 : range.second - static_cast<int>(range.first));
    }

    for (int i = 0; i < count; ++i) {
        table.add16(0);
    }

    return table;
}

// The font's names ("name"), in Windows Unicode.
Bytes names(const std::string& familyName) {
    const std::vector<std::pair<int, std::string>> entries = {
        {1, familyName}, {2, "Regular"}, {4, familyName}, {6, "ReTrickyGameFont"}};
    Bytes table;
    table.add16(0);
    table.add16(static_cast<int>(entries.size()));
    table.add16(6 + 12 * static_cast<int>(entries.size()));
    Bytes text;

    for (const auto& [id, name] : entries) {
        table.add16(3);
        table.add16(1);
        table.add16(0x409); // English.
        table.add16(id);
        table.add16(static_cast<int>(name.size() * 2));
        table.add16(static_cast<int>(text.data.size()));

        for (const char c : name) {
            text.add16(static_cast<std::uint32_t>(static_cast<unsigned char>(c)));
        }
    }

    table.data.insert(table.data.end(), text.data.begin(), text.data.end());
    return table;
}

} // namespace

std::optional<BitmapFont> gameFontFromBytes(const std::vector<std::uint8_t>& bytes) {
    if (bytes.size() < 0x20 || std::memcmp(bytes.data(), "FNTF", 4) != 0) {
        return std::nullopt;
    }

    const std::size_t count = read16(bytes, 0x0A);
    const std::size_t listStart = read32(bytes, 0x14);
    const std::size_t pictureStart = read32(bytes, 0x1C);
    if (listStart + count * kLetterSize > bytes.size() ||
        pictureStart + kPictureHeaderSize > bytes.size()) {
        return std::nullopt;
    }

    const int pictureWidth = static_cast<int>(read16(bytes, pictureStart + 4));
    const int pictureHeight = static_cast<int>(read16(bytes, pictureStart + 6));
    const std::size_t pixelStart = pictureStart + kPictureHeaderSize;
    if (pixelStart + static_cast<std::size_t>(pictureWidth * pictureHeight) / 2 > bytes.size()) {
        return std::nullopt;
    }

    auto pixel = [&](int x, int y) -> std::uint8_t {
        const auto index = static_cast<std::size_t>(y * pictureWidth + x);
        const std::uint8_t pair = bytes[pixelStart + index / 2];
        return index % 2 == 0 ? static_cast<std::uint8_t>(pair >> 4)
                              : static_cast<std::uint8_t>(pair & 0x0F);
    };

    BitmapFont font;
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t at = listStart + i * kLetterSize;
        BitmapLetter letter;
        letter.character = static_cast<char32_t>(read16(bytes, at));
        letter.width = bytes[at + 2];
        letter.height = bytes[at + 3];
        const int x = static_cast<int>(read16(bytes, at + 4));
        const int y = static_cast<int>(read16(bytes, at + 6));
        letter.advance = bytes[at + 8];
        letter.left = bytes[at + 9];
        letter.top = static_cast<std::int8_t>(bytes[at + 10]);

        // Control characters are the game's own markers, not letters.
        if (letter.character < U' ' || x + letter.width > pictureWidth ||
            y + letter.height > pictureHeight) {
            continue;
        }

        for (int row = 0; row < letter.height; ++row) {
            for (int column = 0; column < letter.width; ++column) {
                letter.pixels.push_back(pixel(x + column, y + row));
            }
        }

        font.letters.push_back(std::move(letter));
    }

    if (font.letters.empty()) {
        return std::nullopt;
    }

    return font;
}

std::optional<BitmapFont> readGameFont(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::nullopt;
    }
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(file)),
                                          std::istreambuf_iterator<char>());
    return gameFontFromBytes(bytes);
}

std::vector<std::uint8_t> trueTypeFromBitmapFont(const BitmapFont& font,
                                                 const std::string& familyName) {
    const Line line = lineOf(font);
    const int unitsPerEm = (line.aboveBaseline + line.belowBaseline) * kUnitsPerPixel;

    // Glyph 0 is the empty "missing letter"; the letters follow in order.
    std::vector<Outline> outlines(1);
    std::vector<char32_t> characters;

    Box fontBounds{0, 0, 0, 0};
    int mostPoints = 0;
    int mostContours = 0;
    int widestAdvance = 0;
    for (const BitmapLetter& letter : font.letters) {
        outlines.push_back(outlineOf(boxesOf(letter, line)));
        characters.push_back(letter.character);
        const Outline& outline = outlines.back();
        fontBounds.left = std::min(fontBounds.left, outline.bounds.left);
        fontBounds.bottom = std::min(fontBounds.bottom, outline.bounds.bottom);
        fontBounds.right = std::max(fontBounds.right, outline.bounds.right);
        fontBounds.top = std::max(fontBounds.top, outline.bounds.top);
        mostPoints = std::max(mostPoints, outline.points);
        mostContours = std::max(mostContours, outline.contours);
        widestAdvance = std::max(widestAdvance, letter.advance * kUnitsPerPixel);
    }

    const int glyphCount = static_cast<int>(outlines.size());

    // Outlines, and where each starts.
    Bytes glyf;
    Bytes loca;
    for (const Outline& outline : outlines) {
        loca.add32(static_cast<std::uint32_t>(glyf.data.size()));
        glyf.data.insert(glyf.data.end(), outline.bytes.data.begin(), outline.bytes.data.end());
    }
    loca.add32(static_cast<std::uint32_t>(glyf.data.size()));

    // Advance and left edge of each glyph.
    Bytes hmtx;
    hmtx.add16(0);
    hmtx.add16(0);
    for (std::size_t i = 0; i < font.letters.size(); ++i) {
        hmtx.add16(font.letters[i].advance * kUnitsPerPixel);
        hmtx.add16(outlines[i + 1].bounds.left);
    }

    Bytes head;
    head.add32(0x00010000); // Version.
    head.add32(0x00010000); // Font revision.
    head.add32(0);          // Checksum adjustment, filled in at the end.
    head.add32(0x5F0F3CF5); // Magic number.
    head.add16(0x000B);     // Baseline at y 0, whole-number sizes and advances.
    head.add16(unitsPerEm);
    head.add64(0); // Created.
    head.add64(0); // Modified.
    head.add16(fontBounds.left);
    head.add16(fontBounds.bottom);
    head.add16(fontBounds.right);
    head.add16(fontBounds.top);
    head.add16(0); // Regular style.
    head.add16(8); // Smallest readable size.
    head.add16(2); // Left to right.
    head.add16(1); // "loca" holds 32-bit offsets.
    head.add16(0);

    Bytes hhea;
    hhea.add32(0x00010000);
    hhea.add16(line.aboveBaseline * kUnitsPerPixel);  // Ascender.
    hhea.add16(-line.belowBaseline * kUnitsPerPixel); // Descender.
    hhea.add16(0);                                    // Line gap.
    hhea.add16(widestAdvance);
    hhea.add16(fontBounds.left);
    hhea.add16(0);
    hhea.add16(fontBounds.right);
    hhea.add16(1); // Upright caret.
    hhea.add16(0);
    hhea.add16(0);
    for (int i = 0; i < 4; ++i) {
        hhea.add16(0);
    }
    hhea.add16(0);
    hhea.add16(glyphCount);

    Bytes maxp;
    maxp.add32(0x00010000);
    maxp.add16(glyphCount);
    maxp.add16(mostPoints);
    maxp.add16(mostContours);
    maxp.add16(0);
    maxp.add16(0);
    maxp.add16(2); // Zones.
    for (int i = 0; i < 8; ++i) {
        maxp.add16(0);
    }

    Bytes post;
    post.add32(0x00030000); // No glyph names.
    post.add32(0);          // Upright.
    post.add16(-kUnitsPerPixel * 2);
    post.add16(kUnitsPerPixel);
    for (int i = 0; i < 5; ++i) {
        post.add32(0);
    }

    // The tables, in the order of their names, as TrueType asks.
    std::vector<std::pair<std::string, Bytes>> tables = {{"cmap", characterMap(characters)},
                                                         {"glyf", glyf},
                                                         {"head", head},
                                                         {"hhea", hhea},
                                                         {"hmtx", hmtx},
                                                         {"loca", loca},
                                                         {"maxp", maxp},
                                                         {"name", names(familyName)},
                                                         {"post", post}};

    const int tableCount = static_cast<int>(tables.size());
    int searchRange = 1;
    int entrySelector = 0;
    while (searchRange * 2 <= tableCount) {
        searchRange *= 2;
        ++entrySelector;
    }

    Bytes file;
    file.add32(0x00010000);
    file.add16(tableCount);
    file.add16(searchRange * 16);
    file.add16(entrySelector);
    file.add16(tableCount * 16 - searchRange * 16);

    std::size_t offset = 12 + 16 * tables.size();
    std::size_t headOffset = 0;
    for (auto& [tag, table] : tables) {
        const std::size_t length = table.data.size();
        table.padTo4();

        for (const char c : tag) {
            file.add8(static_cast<std::uint32_t>(c));
        }

        file.add32(checksum(table.data));
        file.add32(static_cast<std::uint32_t>(offset));
        file.add32(static_cast<std::uint32_t>(length));
        if (tag == "head") {
            headOffset = offset;
        }

        offset += table.data.size();
    }

    for (const auto& entry : tables) {
        file.data.insert(file.data.end(), entry.second.data.begin(), entry.second.data.end());
    }

    // The whole file's checksum comes out as 0xB1B0AFBA.
    file.set32(headOffset + 8, 0xB1B0AFBAu - checksum(file.data));
    return file.data;
}

} // namespace retricky::fonts
