// What the player is doing in the game, for the launcher to show on Discord.
//
// The game writes it to a small file in the user-data folder each time it changes, and
// the launcher looks at that file while the game runs. Without the launcher nobody reads
// it, and the game carries on just the same.
#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace retricky::ipc {

struct NowPlaying {
    std::string doing; // Such as "Showoff, Garibaldi" or "In the menus".
    std::string who{}; // Such as "Moby, 1:23.4". Empty outside races.

    std::string players{}; // "Single Player" or "Two Players". Empty outside races.

    // For the pictures. Empty outside races. The lessons have a rider but no course.
    std::string course{}; // Such as "Garibaldi".
    std::string rider{};  // Such as "Moby": the first player's.

    bool operator==(const NowPlaying&) const = default;
};

// The file in a user-data folder.
std::filesystem::path nowPlayingPath(const std::filesystem::path& userData);

// Returns false if it could not be written. Waits a moment if the launcher is just
// reading it, so do not call this on the game's thread.
bool writeNowPlaying(const NowPlaying& playing, const std::filesystem::path& path);

// Nothing if there is no such file: the player does not want to share it.
std::optional<NowPlaying> readNowPlaying(const std::filesystem::path& path);

// Takes the file away, if it is there.
void removeNowPlaying(const std::filesystem::path& path);

} // namespace retricky::ipc
