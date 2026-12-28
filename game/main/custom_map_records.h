// The best times and scores on custom maps.
//
// A custom map is raced in the place of one of the game's courses, so the game would
// write its records into that course's. They are kept in a file of their own instead,
// custom_map_records.json, beside the game's saves: one entry for each map, by the name
// of its folder, for every map ever raced.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace custom_map_records {

// The records of one course as the game keeps them: three leaderboards of 0x6C bytes,
// each with five entries of 0x14 (the player's name, 12 bytes; the rider, 4; the time
// or score, 4) and 8 more bytes.
constexpr std::size_t kSize = 0x144;
using Block = std::array<std::uint8_t, kSize>;

// The same leaderboards without any records: no names, no scores, and times of 9:59.99.
Block emptied(Block block);

class Records {
  public:
    // Reads the file, if there is one.
    explicit Records(std::filesystem::path file);

    // Those of the map in this folder, or null if it has none yet.
    const Block* find(const std::string& folder) const;

    // Keeps these for the map, whose title is in the game's letters, and writes the file. Returns
    // whether that worked.
    bool keep(const std::string& folder, const std::string& title, const Block& block);

  private:
    struct Entry {
        std::string folder;
        std::string title; // In UTF-8.
        Block block;
    };

    void read();
    bool write() const;

    std::filesystem::path file_;
    std::vector<Entry> entries_;
};

} // namespace custom_map_records
