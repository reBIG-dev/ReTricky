// HD textures from a pack that the player has imported in the launcher.
//
// The import leaves one file for each of the game's textures it has a picture
// for, in a folder of user-data/textures. The file's name is the hash of the
// texture's contents (see content_hash.h). See docs/graphics/hd-textures.md.
#pragma once

#include "game_window.h"

#include <cstdint>
#include <filesystem>
#include <memory>

namespace hd_textures {

// Where the imported packs are, each in a folder of its own. Looks through
// them on another thread. Call before the game starts.
void setFolder(const std::filesystem::path& textures);

// The HD texture for one of the game's, known by the hash of its contents. Null
// if there is none, or while it is still being read: the game never waits for
// one. Call from the thread that draws, once a frame for each texture drawn.
std::shared_ptr<const game_window::TextureImage> replacementFor(std::uint64_t contentHash);

// Call at the start of each frame. Only so many new textures are shown in one
// frame, as sending them to the graphics card takes time.
void startFrame();

} // namespace hd_textures
