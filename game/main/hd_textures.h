// HD textures from a pack that the player has put in mods/texturepacks (see
// retricky/textures/texture_pack.h and docs/graphics/hd-textures.md).
#pragma once

#include "game_window.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace hd_textures {

// Where the packs are, each in a folder of its own, and where what has been read from
// them is kept to read it faster the next time. Call before the game starts.
void setFolders(const std::filesystem::path& packs, const std::filesystem::path& caches);

// Shows the pack with this name from now on. "" for none. Looks through its files on
// another thread.
void setPack(const std::string& name);

// The HD texture for one of the game's, known by the hash of its contents. Null
// if there is none, or while it is still being read: the game never waits for
// one. Call from the thread that draws, once a frame for each texture drawn.
std::shared_ptr<const game_window::TextureImage> replacementFor(std::uint64_t contentHash);

// Call at the start of each frame. Only so many new textures are shown in one
// frame, as sending them to the graphics card takes time.
void startFrame();

} // namespace hd_textures
