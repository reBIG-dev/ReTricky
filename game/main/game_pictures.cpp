// See game_pictures.h.

#include "game_pictures.h"

#include "content_hash.h"
#include "game_archive.h"
#include "xbox_texture.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <span>
#include <utility>

namespace game_pictures {

namespace {

using Bytes = std::span<const std::uint8_t>;

// A rider's short name in the names of files, and the whole one.
struct Rider {
    const char* inFiles;
    const char* name;
};
constexpr std::array<Rider, 12> kRiders = {{{"brod", "brodi"},
                                            {"eddi", "eddie"},
                                            {"elis", "elise"},
                                            {"jp", "jp"},
                                            {"kaor", "kaori"},
                                            {"luth", "luther"},
                                            {"mac", "mac"},
                                            {"mari", "marisol"},
                                            {"moby", "moby"},
                                            {"psym", "psymon"},
                                            {"seei", "seeiah"},
                                            {"zoe", "zoe"}}};
constexpr int kProfilePhotos = 4;
constexpr int kTrickPhotoFiles = 6; // For each rider...
constexpr int kTrickPhotosInFile = 5;

struct Sheet {
    const char* name;
    const char* file; // In data/textures, without .xsh.
    const char* texture;
};

// hudtrick.xsh has the first two of hudgame.xsh once more.
constexpr Sheet kSheets[] = {
    {"menus/bars", "fe_1", "fe_1"},
    {"menus/logo-and-icons", "fe_1", "fe_2"},
    {"menus/controller", "fe_1", "xbox"},
    {"menus/dvd-background", "fe_1", "dvd1"},
    {"menus/basic-controls", "splash", "cont"},
    {"race/courses-and-red-letters", "hudgame", "map1"},
    {"race/medals-and-tricky-meter", "hudgame", "map4"},
    {"race/signs-and-buttons", "hudgame", "hud1"},
    {"trick-tutorial/controller", "hudtrick", "hud1"},
    {"tips/courses-and-red-letters", "hud", "map1"},
    {"tips/medals-and-tricky-meter", "hud", "map4"},
    {"tips/controller", "hud", "xbox"},
    {"loading/first-screen", "load", "gene"},
    {"loading/globe-and-map", "loading", "loa1"},
    {"loading/logo-and-riders", "loading", "loa2"},
    {"loading/controller", "loading", "lcon"},
    {"dvd-content/eddie", "dvd_char", "dved"},
    {"dvd-content/luther", "dvd_char", "dvlu"},
    {"dvd-content/mac", "dvd_char", "dvmc"},
    {"dvd-content/moby", "dvd_char", "dvmo"},
    {"dvd-content/zoe", "dvd_char", "dvzo"},
    {"dvd-content/elise", "dvd_char", "dvel"},
    {"dvd-content/psymon", "dvd_char", "dvps"},
    {"dvd-content/seeiah", "dvd_char", "dvse"},
    {"dvd-content/brodi", "dvd_char", "dvbr"},
    {"dvd-content/marisol", "dvd_char", "dvma"},
    {"dvd-content/photos-ssx", "dvd_main", "dssx"},
    {"dvd-content/photos-tracks", "dvd_main", "dtra"},
    {"dvd-content/photos-tricks", "dvd_main", "dtrk"},
    {"dvd-content/photos-characters", "dvd_main", "dcha"},
    {"dvd-content/photos-voices", "dvd_main", "dvoi"},
    {"dvd-content/photos-music", "dvd_main", "dmus"},
    {"dvd-content/photos-sound", "dvd_main", "daud"},
    {"dvd-content/photos-jukebox", "dvd_main", "djuk"},
    {"dvd-content/photos-demos", "dvd_main", "ddem"},
};

// The cards of the screen shown while a course loads, in data/textures/xboxload.big.
constexpr Sheet kLoadingCards[] = {
    {"loading/mode-race", "ldmoderace", "mdra"},
    {"loading/mode-freeride", "ldmodefreeride", "mdfr"},
    {"loading/mode-showoff", "ldmodeshowoff", "mdso"},
    {"loading/mode-time-challenge", "ldmodetimec", "mdtc"},
    {"loading/course-alaska", "ldtrackalas", "vnal"},
    {"loading/course-aloha", "ldtrackaloh", "vnai"},
    {"loading/course-elysium", "ldtrackelys", "vnea"},
    {"loading/course-garibaldi", "ldtrackgari", "vnga"},
    {"loading/course-merqury", "ldtrackmerq", "vnmm"},
    {"loading/course-mesablanca", "ldtrackmesa", "vnmb"},
    {"loading/course-pipedream", "ldtrackpipe", "vnpd"},
    {"loading/course-snowdream", "ldtracksnow", "vnsd"},
    {"loading/course-tokyo", "ldtracktoky", "vntm"},
    {"loading/course-untracked", "ldtrackuntr", "vnut"},
    {"loading/rider-brodi", "ldriderbrodi", "chbr"},
    {"loading/rider-eddie", "ldridereddie", "ched"},
    {"loading/rider-elise", "ldriderelise", "chel"},
    {"loading/rider-jp", "ldriderjp", "chjp"},
    {"loading/rider-kaori", "ldriderkaori", "chka"},
    {"loading/rider-luther", "ldriderluther", "chlu"},
    {"loading/rider-mac", "ldridermac", "chmc"},
    {"loading/rider-marisol", "ldridermarisol", "chma"},
    {"loading/rider-moby", "ldridermoby", "chmo"},
    {"loading/rider-psymon", "ldriderpsymon", "chps"},
    {"loading/rider-seeiah", "ldriderseeiah", "chse"},
    {"loading/rider-zoe", "ldriderzoe", "chzo"},
};

constexpr Sheet kFonts[] = {
    {"letters/large", "title", ""},
    {"letters/medium", "menu", ""},
    {"letters/small", "smlfont", ""},
};

Source fontSource(const Sheet& font) {
    return {font.name, std::string("data/fonts/") + font.file + ".ffn", "", ""};
}

std::string inTextures(const std::string& name) {
    return "data/textures/" + name + ".xsh";
}

std::string twoDigits(int number) {
    char text[16];
    std::snprintf(text, sizeof(text), "%02d", number);
    return text;
}

// ---- Reading the game's files ----

std::uint32_t littleEndian(Bytes bytes, std::size_t at, std::size_t size) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < size && at + i < bytes.size(); ++i) {
        value |= std::uint32_t{bytes[at + i]} << (8 * i);
    }
    return value;
}

// The header before a picture's pixels: the format in byte 0, the width in
// bytes 4 and 5, the height in bytes 6 and 7.
constexpr std::size_t kHeaderSize = 16;
enum FileFormat : std::uint32_t {
    kDxt1 = 0x60,
    kDxt3 = 0x61,
    kFourBitGrey = 0x7A,
    kBgra = 0x7D,
};

// Where a texture's header is in a texture file (.xsh). The file starts with
// "SHPX", its size, the number of textures and a version, 4 bytes each. Then
// comes for each texture its 4-letter name and 4 bytes saying where it is.
std::optional<std::size_t> findTexture(Bytes file, const std::string& name) {
    constexpr std::size_t kListStart = 16;
    constexpr std::size_t kEntrySize = 8;
    const std::size_t count = littleEndian(file, 8, 4);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t entry = kListStart + i * kEntrySize;
        if (entry + kEntrySize > file.size()) {
            break;
        }

        if (std::equal(name.begin(), name.end(), file.begin() + static_cast<std::ptrdiff_t>(entry),
                       [](char a, std::uint8_t b) { return static_cast<std::uint8_t>(a) == b; })) {
            return littleEndian(file, entry + 4, 4);
        }
    }

    return std::nullopt;
}

// Puts the pixels of a square picture in the order the Xbox's graphics chip
// keeps them: the bits of x and y take turns in a pixel's place.
std::vector<std::uint8_t> swizzled(Bytes pixels, std::size_t size, std::size_t bytesPerPixel) {
    const auto spread = [](std::size_t value) {
        std::size_t result = 0;
        for (std::size_t bit = 0; value >> bit != 0; ++bit) {
            result |= ((value >> bit) & 1) << (2 * bit);
        }

        return result;
    };

    std::vector<std::uint8_t> result(size * size * bytesPerPixel);
    for (std::size_t y = 0; y < size; ++y) {
        for (std::size_t x = 0; x < size; ++x) {
            const std::size_t from = (y * size + x) * bytesPerPixel;
            const std::size_t to = (spread(x) | spread(y) << 1) * bytesPerPixel;
            for (std::size_t byte = 0; byte < bytesPerPixel; ++byte) {
                result[to + byte] = pixels[from + byte];
            }
        }
    }

    return result;
}

Picture pictureOfSize(std::size_t size) {
    Picture picture;
    picture.image.width = static_cast<std::uint32_t>(size);
    picture.image.height = static_cast<std::uint32_t>(size);
    return picture;
}

// A picture of 4 bytes a pixel: blue, green, red and alpha.
std::optional<Picture> readBgra(Bytes pixels, std::size_t size) {
    constexpr std::size_t kPixelSize = 4;
    if (pixels.size() < size * size * kPixelSize) {
        return std::nullopt;
    }
    Picture picture = pictureOfSize(size);
    for (std::size_t i = 0; i < size * size; ++i) {
        const Bytes bgra = pixels.subspan(i * kPixelSize, kPixelSize);
        picture.image.pixels.push_back(std::uint32_t{bgra[2]} | std::uint32_t{bgra[1]} << 8 |
                                       std::uint32_t{bgra[0]} << 16 | std::uint32_t{bgra[3]} << 24);
    }
    picture.contentHash = hashOfContents(swizzled(pixels, size, kPixelSize));
    return picture;
}

// A compressed picture, which the game hands to the graphics chip as it is.
std::optional<Picture> readCompressed(Bytes pixels, std::size_t size, bool dxt1) {
    xbox_texture::Description description;
    const auto sizeAsPower = static_cast<std::uint32_t>(std::countr_zero(size));
    const std::uint32_t colourFormat = dxt1 ? 0x0C : 0x0E;
    const std::uint32_t format =
        sizeAsPower << 24 | sizeAsPower << 20 | 1u << 16 | colourFormat << 8;
    if (!xbox_texture::describe(format, 0, description) || pixels.size() < description.dataSize()) {
        return std::nullopt;
    }
    pixels = pixels.first(description.dataSize());
    Picture picture = pictureOfSize(size);
    picture.image.pixels = xbox_texture::decode(description, pixels);
    picture.contentHash = hashOfContents(pixels);
    return picture;
}

// A font (.ffn) starts with "FNTF"; bytes 28 to 31 say where its picture is.
// That has 4 bits a pixel, which say how solid the white letters are. The game
// makes a square texture of it, 4 bits for each of alpha, red, green and blue.
std::optional<Picture> readFontPicture(Bytes file) {
    const std::size_t start = littleEndian(file, 28, 4);
    if (start + kHeaderSize > file.size() || littleEndian(file, start, 1) != kFourBitGrey) {
        return std::nullopt;
    }

    const std::size_t width = littleEndian(file, start + 4, 2);
    const std::size_t height = littleEndian(file, start + 6, 2);
    const Bytes pixels = file.subspan(start + kHeaderSize);
    if (!std::has_single_bit(width) || height > width || pixels.size() < width * height / 2) {
        return std::nullopt;
    }

    Picture picture = pictureOfSize(width);
    picture.image.pixels.assign(width * width, 0x00FFFFFF);
    std::vector<std::uint8_t> asTheGame(width * width * 2);
    for (std::size_t i = 0; i < width * height; ++i) {
        const std::uint32_t two = pixels[i / 2];
        const std::uint32_t solid = i % 2 == 0 ? two >> 4 : two & 0xF;
        picture.image.pixels[i] |= (solid * 0x11) << 24;
        asTheGame[2 * i] = 0xFF;
        asTheGame[2 * i + 1] = static_cast<std::uint8_t>(solid << 4 | 0xF);
    }

    picture.contentHash = hashOfContents(swizzled(asTheGame, width, 2));
    return picture;
}

// The list of letters: 12 bytes each, right behind the font's header.
std::optional<Font> readFontLetters(Bytes file) {
    constexpr std::size_t kLetterSize = 12;
    const std::size_t count = littleEndian(file, 10, 2);
    const std::size_t start = littleEndian(file, 20, 4);
    const std::size_t picture = littleEndian(file, 28, 4);
    if (start + count * kLetterSize > file.size() || picture + kHeaderSize > file.size()) {
        return std::nullopt;
    }

    Font font;
    font.pictureSize = static_cast<float>(littleEndian(file, picture + 4, 2));
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t at = start + i * kLetterSize;
        const auto number = [&](std::size_t offset, std::size_t size) {
            return static_cast<int>(littleEndian(file, at + offset, size));
        };

        Letter letter;
        letter.character = number(0, 2);
        letter.width = number(2, 1);
        letter.height = number(3, 1);
        letter.x = number(4, 2);
        letter.y = number(6, 2);
        letter.advance = number(8, 1);
        letter.left = static_cast<std::int8_t>(number(9, 1)); // Can be negative.
        letter.top = static_cast<std::int8_t>(number(10, 1));
        font.letters.push_back(letter);
    }

    return font;
}

std::optional<Picture> readTexture(Bytes file, const std::string& name) {
    const std::optional<std::size_t> start = findTexture(file, name);
    if (!start || *start + kHeaderSize > file.size()) {
        return std::nullopt;
    }

    const std::size_t width = littleEndian(file, *start + 4, 2);
    if (!std::has_single_bit(width) || littleEndian(file, *start + 6, 2) != width) {
        return std::nullopt; // All the pictures listed are square.
    }

    const Bytes pixels = file.subspan(*start + kHeaderSize);
    switch (littleEndian(file, *start, 1)) {
    case kBgra:
        return readBgra(pixels, width);
    case kDxt1:
        return readCompressed(pixels, width, true);
    case kDxt3:
        return readCompressed(pixels, width, false);
    default:
        return std::nullopt;
    }
}

} // namespace

std::vector<Source> all() {
    std::vector<Source> list;
    for (const Sheet& font : kFonts) {
        list.push_back(fontSource(font));
    }

    for (const Sheet& sheet : kSheets) {
        list.push_back({sheet.name, inTextures(sheet.file), "", sheet.texture});
    }

    for (const Sheet& card : kLoadingCards) {
        list.push_back({card.name, "data/textures/xboxload.big", std::string(card.file) + ".xsh",
                        card.texture});
    }

    for (const Rider& rider : kRiders) {
        const std::string inFiles = rider.inFiles;
        const std::string name = rider.name;
        for (int photo = 1; photo <= kProfilePhotos; ++photo) {
            const std::string number = std::to_string(photo);
            list.push_back({"rider-profiles/" + name + "-" + number, inTextures("rp_" + inFiles),
                            "", "rpb" + number});
        }

        list.push_back(
            {"trick-book/" + name + "-portrait", inTextures("tbc_" + inFiles), "", "tkb1"});
        for (int photo = 0; photo < kTrickPhotoFiles * kTrickPhotosInFile; ++photo) {
            const std::string file = std::to_string(photo / kTrickPhotosInFile);
            list.push_back({"trick-book/" + name + "-" + twoDigits(photo),
                            inTextures("tb_" + inFiles + file), "", "tb" + twoDigits(photo)});
        }
    }

    return list;
}

Source largeLetters() {
    return fontSource(kFonts[0]);
}

void Reader::open(const Source& source) {
    const std::string wanted = source.file + "/" + source.packed;
    if (wanted != openFile_) {
        std::ifstream file(gameData_ / source.file, std::ios::binary);
        bytes_.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
        if (!source.packed.empty()) {
            bytes_ = game_archive::readFile(bytes_, source.packed).value_or(game_archive::Bytes{});
        }
        openFile_ = wanted;
    }
}

std::optional<Font> Reader::readFont(const Source& source) {
    open(source);
    return readFontLetters(bytes_);
}

std::optional<Picture> Reader::read(const Source& source) {
    open(source);
    return source.texture.empty() ? readFontPicture(bytes_) : readTexture(bytes_, source.texture);
}

} // namespace game_pictures
