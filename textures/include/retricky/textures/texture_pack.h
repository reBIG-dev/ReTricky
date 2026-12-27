// HD texture packs: folders of pictures that take the place of the game's textures.
//
// The player puts each pack in a folder of its own in mods/texturepacks. A picture in
// it, PNG or DDS, is known by its name, which can be of two kinds:
//
//   The Xbox's: the hash of the texture's contents (16 digits, see
//   game/main/content_hash.h). Such a picture is shown as it is.
//
//   The PlayStation 2's: the codes a PS2 emulator uses, as in the pack by Bl4ckH4nd. A
//   list that comes with ReTricky (assets/texture-packs) says which of the Xbox's
//   textures each stands for. The PS2 keeps its textures darker, so these are made to
//   look like the Xbox's when they are read.
//
// The packs themselves are never changed. See docs/graphics/hd-textures.md.
#pragma once

#include "retricky/textures/texture_file.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace retricky::textures {

// How the PS2 stored a texture.
enum class Look {
    kScene, // Courses, riders and the crowd: at half the brightness.
    kMenu,  // Menus and the race HUD: a little darker.
};

// One line of the list of PS2 names.
struct Ps2Texture {
    std::string name;
    std::uint64_t contentHash = 0; // Of the Xbox texture it stands for.
    Look look = Look::kScene;
    // What is see-through in it is black, and needs the colours beside it.
    bool cutout = false;
};

// Reads a list. Lines that start with # and lines with mistakes are left out.
std::vector<Ps2Texture> readPs2List(std::string_view text);

// The list that is part of the program.
const std::vector<Ps2Texture>& ps2List();

// One picture of a pack.
struct PackPicture {
    std::filesystem::path file;
    std::optional<Ps2Texture> ps2; // Not set: the file has the Xbox's name.
};

// A pack's pictures, by the content hash of the texture each takes the place of. They can
// be in the pack's folder or in folders in it.
using Pack = std::unordered_map<std::uint64_t, PackPicture>;
Pack readPack(const std::filesystem::path& folder, const std::vector<Ps2Texture>& list = ps2List());

// The names of the packs in a folder, from A to Z: the folders in it that have at least
// one picture that can be used.
std::vector<std::string> packsIn(const std::filesystem::path& folder);

// A picture's pixels, row by row. Each is 4 bytes: red, green, blue and alpha.
struct Picture {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint32_t> pixels;
};

// Reads a PNG file. The game has a reader for those (SDL's); this library has none.
using PngReader = std::function<std::optional<Picture>(const std::filesystem::path&)>;

// Reads a picture of a pack, makes it look like the Xbox's if it is a PS2 one, and gives
// it smaller levels. Nothing if the file is damaged, not in a format that ReTricky reads,
// or its sides are not multiples of 4, which graphics cards need.
//
// That work takes a moment, so its result is kept in a file of the folder cache, and read
// from there the next time unless the picture has changed.
std::optional<CompressedTexture> readPicture(const PackPicture& picture, std::uint64_t contentHash,
                                             const std::filesystem::path& cache,
                                             const PngReader& readPng);

// Makes a picture look like the Xbox's if it is a PS2 one, and gives it smaller levels.
CompressedTexture prepare(Picture picture, const std::optional<Ps2Texture>& ps2);

// A content hash as text, such as 00c1f7a26b3f9d04, and the hash in a file's name (0 if
// it is not one).
std::string hashText(std::uint64_t contentHash);
std::uint64_t hashInFileName(const std::filesystem::path& file);

} // namespace retricky::textures
