// Reads files out of the game's .big archives, for the few things ReTricky
// needs before the game has loaded them itself.
//
// An archive starts with a list of the files in it. Numbers are big-endian:
//   2 bytes  C0 FB
//   2 bytes  size of the list
//   2 bytes  number of files
//   then for each file: 3 bytes where it starts, 3 bytes its size in the
//   archive, and its name, ending in a zero byte
//
// Most files in an archive are packed: they start with 10 FB and their full
// size in 3 bytes, followed by commands that each add some new bytes and then
// repeat some of the bytes already unpacked.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace game_archive {

using Bytes = std::vector<std::uint8_t>;

// The file with this name, unpacked, or nothing if it is not in the archive
// or is damaged.
std::optional<Bytes> readFile(std::span<const std::uint8_t> archive, std::string_view name);

// Unpacks one packed file. Nothing if it is not one, or is damaged.
std::optional<Bytes> unpack(std::span<const std::uint8_t> packed);

} // namespace game_archive
