// See custom_map_records.h.

#include "custom_map_records.h"

#include "retricky/core/log.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <string_view>
#include <system_error>
#include <utility>

namespace custom_map_records {
namespace {

constexpr std::size_t kBoards = 3;
constexpr std::size_t kBoardSize = 0x6C;
constexpr std::size_t kPlaces = 5;
constexpr std::size_t kPlaceSize = 0x14;
constexpr std::size_t kNameSize = 12;
constexpr std::size_t kRider = 0xC;
constexpr std::size_t kValue = 0x10;

// After the places of a leaderboard: whether more is better there, as with scores.
constexpr std::size_t kMoreIsBetter = 0x68;

// 9:59.99 in hundredths of a second, the longest time the game can show. Any time has to
// be better than what an empty place holds, or the game would never write one there.
constexpr std::uint32_t kNoTime = 59999;

constexpr std::string_view kMapStart = "\"map\": \"";
constexpr std::string_view kTitleStart = "\"title\": \"";
constexpr std::string_view kBlockStart = "\"block\": \"";
constexpr std::string_view kHexDigits = "0123456789abcdef";

std::uint32_t readNumber(const Block& block, std::size_t position) {
    std::uint32_t number = 0;
    std::memcpy(&number, block.data() + position, sizeof(number));
    return number;
}

// The game's letters are Latin-1.
std::string toUtf8(std::string_view text) {
    std::string converted;
    for (const char character : text) {
        const auto code = static_cast<unsigned char>(character);
        if (code < 0x80) {
            converted += character;
        } else {
            converted += static_cast<char>(0xC0 | code >> 6);
            converted += static_cast<char>(0x80 | (code & 0x3F));
        }
    }
    return converted;
}

// The text in the file, with its quotes.
std::string inQuotes(std::string_view text) {
    std::string written = "\"";
    for (const char character : text) {
        if (character == '"' || character == '\\') {
            written += '\\';
        }
        written += static_cast<unsigned char>(character) < 0x20 ? '?' : character;
    }
    return written + "\"";
}

// The text that starts at position, up to its closing quote.
std::string textAt(std::string_view json, std::size_t position) {
    std::string text;
    for (; position < json.size() && json[position] != '"'; ++position) {
        if (json[position] == '\\' && position + 1 < json.size()) {
            ++position;
        }
        text += json[position];
    }
    return text;
}

// The text with this beginning in the entry, or nothing.
std::optional<std::string> findText(std::string_view entry, std::string_view start) {
    const std::size_t position = entry.find(start);
    if (position == std::string_view::npos) {
        return std::nullopt;
    }
    return textAt(entry, position + start.size());
}

std::string toHex(const Block& block) {
    std::string text;
    for (const std::uint8_t byte : block) {
        text += kHexDigits[byte >> 4];
        text += kHexDigits[byte & 0xF];
    }
    return text;
}

std::optional<Block> fromHex(std::string_view text) {
    Block block{};
    if (text.size() != 2 * kSize) {
        return std::nullopt;
    }

    for (std::size_t i = 0; i < kSize; ++i) {
        const std::size_t high = kHexDigits.find(text[2 * i]);
        const std::size_t low = kHexDigits.find(text[2 * i + 1]);
        if (high == std::string_view::npos || low == std::string_view::npos) {
            return std::nullopt;
        }
        block[i] = static_cast<std::uint8_t>(high << 4 | low);
    }
    return block;
}

// One leaderboard, for whoever reads the file. ReTricky reads the block.
std::string describeBoard(const Block& block, std::size_t board) {
    std::string text = "        [";
    for (std::size_t place = 0; place < kPlaces; ++place) {
        const std::size_t start = board * kBoardSize + place * kPlaceSize;
        const auto* name = reinterpret_cast<const char*>(block.data() + start);
        const std::string_view fullName(name, kNameSize);
        text += place == 0 ? "" : ", ";
        text += "{ \"name\": " + inQuotes(toUtf8(fullName.substr(0, fullName.find('\0')))) +
                ", \"rider\": " + std::to_string(readNumber(block, start + kRider)) +
                ", \"value\": " + std::to_string(readNumber(block, start + kValue)) + " }";
    }
    return text + "]";
}

} // namespace

Block emptied(Block block) {
    for (std::size_t board = 0; board < kBoards; ++board) {
        const bool isOfTimes = block[board * kBoardSize + kMoreIsBetter] == 0;
        const std::uint32_t none = isOfTimes ? kNoTime : 0;

        for (std::size_t place = 0; place < kPlaces; ++place) {
            std::uint8_t* entry = block.data() + board * kBoardSize + place * kPlaceSize;
            std::fill_n(entry, kNameSize, std::uint8_t{0});
            std::memcpy(entry + kValue, &none, sizeof(none));
        }
    }
    return block;
}

Records::Records(std::filesystem::path file) : file_(std::move(file)) {
    read();
}

void Records::read() {
    std::ifstream file(file_, std::ios::binary);
    const std::string json((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    file.close();

    bool damaged = !json.empty() && json.find("\"maps\": [") == std::string::npos;
    std::size_t start = json.find(kMapStart);
    while (start != std::string::npos) {
        const std::size_t next = json.find(kMapStart, start + kMapStart.size());
        const std::string_view entry = std::string_view(json).substr(start, next - start);
        const std::optional<std::string> folder = findText(entry, kMapStart);
        const std::optional<std::string> hex = findText(entry, kBlockStart);
        const std::optional<Block> block = hex ? fromHex(*hex) : std::nullopt;
        if (folder && block) {
            entries_.push_back({*folder, findText(entry, kTitleStart).value_or(*folder), *block});
        } else {
            damaged = true;
        }
        start = next;
    }

    if (damaged) {
        // The next record would write over what could not be read.
        std::filesystem::path copy = file_;
        copy.replace_extension(".damaged.json");
        std::error_code ignored;
        std::filesystem::copy_file(file_, copy, std::filesystem::copy_options::overwrite_existing,
                                   ignored);
        retricky::core::logWarning("custom-maps",
                                   "Some of custom_map_records.json could not be read. The file "
                                   "as it was is kept as custom_map_records.damaged.json");
    }
}

const Block* Records::find(const std::string& folder) const {
    const auto entry = std::ranges::find(entries_, folder, &Entry::folder);
    return entry != entries_.end() ? &entry->block : nullptr;
}

bool Records::keep(const std::string& folder, const std::string& title, const Block& block) {
    const auto entry = std::ranges::find(entries_, folder, &Entry::folder);
    if (entry != entries_.end()) {
        entry->title = toUtf8(title);
        entry->block = block;
    } else {
        entries_.push_back({folder, toUtf8(title), block});
    }
    return write();
}

bool Records::write() const {
    std::string json = "{\n"
                       "  \"about\": \"The best times and scores on custom maps, by the name of "
                       "the map's folder. boards: the course's three leaderboards. block: the "
                       "same as the game keeps them, which is what ReTricky reads.\",\n"
                       "  \"maps\": [";
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        const Entry& entry = entries_[i];
        json += i == 0 ? "\n" : ",\n";
        json +=
            "    { \"map\": " + inQuotes(entry.folder) + ", \"title\": " + inQuotes(entry.title);
        json += ",\n      \"boards\": [\n";
        for (std::size_t board = 0; board < kBoards; ++board) {
            json += describeBoard(entry.block, board) + (board + 1 < kBoards ? ",\n" : "\n");
        }
        json += "      ],\n      \"block\": \"" + toHex(entry.block) + "\" }";
    }
    json += "\n  ]\n}\n";

    // Written beside it first, so that the records are never half saved.
    std::error_code error;
    std::filesystem::create_directories(file_.parent_path(), error);
    std::filesystem::path unfinished = file_;
    unfinished += ".new";
    std::ofstream file(unfinished, std::ios::binary);
    file << json;
    file.close();
    if (file) {
        std::filesystem::rename(unfinished, file_, error);
    }
    if (!file || error) {
        retricky::core::logWarning("custom-maps", "custom_map_records.json could not be written");
        return false;
    }
    return true;
}

} // namespace custom_map_records
