// The pictures of the custom textures in use, by the pictures of the game that they take
// the place of.
//
// Call all of this on the game's threads only, one of which runs at a time.
#pragma once

#include "game_window.h"

#include "retricky/modding/custom_texture_packages.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace custom_texture_pictures {

// Uses these from now on, and no others. Where two have a picture for the same one of the
// game's, the one put in use last wins. They have to stay where they are in memory.
void use(const std::vector<const custom_texture_packages::Item*>& items);

// The picture in place of the game's with this hash of its full-size pixels and this size,
// or null. Its file is read when it is first asked for, and it is kept while it is in use.
std::shared_ptr<const game_window::TextureImage>
replacementFor(std::uint64_t hash, std::uint32_t width, std::uint32_t height);

} // namespace custom_texture_pictures
