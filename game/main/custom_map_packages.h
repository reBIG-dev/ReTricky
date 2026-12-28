// Custom maps as they are in mods/maps: each in a folder of its own, with
//   custom.big        the course, made by the map converter
//   Slopesmith.json   its title, author, description and version
//   preview.png       the picture for the venue's screen (optional)
//
// See docs/game/custom-maps.md.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace custom_map_packages {

// The texts are in the characters of the game's letters (Latin-1), with a "?" for any
// that those do not have.
struct Map {
    std::string folder; // The name of its folder, in UTF-8, which tells maps apart.
    std::string title;
    std::string author;
    std::string description; // Can be empty, and so can the version.
    std::string version;
    std::filesystem::path course;
    std::filesystem::path preview; // Empty if there is none.
};

// The maps in this folder, sorted by title. The log says why one is left out.
std::vector<Map> findMaps(const std::filesystem::path& mapsFolder);

// The text with this name in a JSON file, in the characters of the game's letters.
// Only looks at the file's outermost names: other parts of Slopesmith's files use
// some of the same ones. Empty if there is none.
std::string readText(std::string_view json, std::string_view name);

// The game looks for the files in a course's archive by the course's own name, such as
// "gari". The converter names them "custom", so that a map can take the place of any
// course. This is the archive with its files renamed for one. Nothing if it is not such
// an archive, or is damaged.
std::optional<std::vector<std::uint8_t>> renamedFor(std::string_view course,
                                                    std::span<const std::uint8_t> archive);

} // namespace custom_map_packages
