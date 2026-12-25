// Imports an HD texture pack that the player has downloaded.
//
// Packs for the PlayStation 2 game have files named after codes that a PS2
// emulator uses. A list that comes with ReTricky (assets/texture-packs) says
// which of the Xbox game's textures each file stands for. The import looks for
// those files, makes them look like the Xbox's (the PS2 keeps its textures
// darker) and saves them under the hash of the Xbox texture, which is how the
// game finds them (game/main/hd_textures.h). The pack itself is not changed.
// See docs/graphics/hd-textures.md.
#pragma once

#include "retricky/textures/texture_file.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace retricky::textures {

// How the PS2 stored a texture.
enum class Look {
    kScene, // Courses, riders and the crowd: at half the brightness.
    kMenu,  // Menus and the race HUD: a little darker.
};

// One line of a pack's list.
struct PackEntry {
    std::string file;              // Its name in the pack, without .dds.
    std::uint64_t contentHash = 0; // Of the Xbox texture it stands for.
    Look look = Look::kScene;
    // What is see-through in it is black, and needs the colours beside it.
    bool cutout = false;
};

// Reads a list. Lines that start with # and lines with mistakes are left out.
std::vector<PackEntry> readPackList(std::string_view text);

// The list of the pack by Bl4ckH4nd, which is part of the program.
std::vector<PackEntry> bl4ckh4ndList();

// Makes a picture of the pack look like the Xbox's, and gives it mip levels.
CompressedTexture convertTexture(const CompressedTexture& original, const PackEntry& entry);

// The name of an imported texture's file, such as 00c1f7a26b3f9d04.dds, and the
// hash in such a name (0 if it is not one).
std::string importedFileName(std::uint64_t contentHash);
std::uint64_t hashInFileName(const std::filesystem::path& file);

// How far an import is. Can be read on another thread meanwhile.
struct ImportProgress {
    std::atomic<std::size_t> done = 0;
    std::atomic<std::size_t> total = 0;
    std::atomic<bool> stop = false; // Set to true to give up.
};

struct ImportResult {
    std::size_t imported = 0;
    std::size_t missing = 0;    // On the list but not in the folder.
    std::size_t unreadable = 0; // Damaged, or not in a format ReTricky reads.
    std::string problem;        // Why nothing was imported, or "".
};

// Imports a pack. packFolder is the player's: the pack's files can be in it or
// in folders in it. The import goes into importedFolder, which takes the place
// of an earlier import only once it is complete.
ImportResult importPack(const std::vector<PackEntry>& list, const std::filesystem::path& packFolder,
                        const std::filesystem::path& importedFolder, ImportProgress& progress);

} // namespace retricky::textures
