// Pictures and letters of the player's own in the game's menus and race HUD.
//
// A PNG file in user-data/pictures with the name of one of the game's pictures
// (see game_pictures.h), such as rider-profiles/mac-1.png, is shown in its place.
// It can be much larger, and so sharp on a large screen. ReTricky includes such
// files for the three sheets of letters; the player's come before those. Where
// there is no file, the game's own picture is shown. See
// docs/graphics/own-pictures.md.
#pragma once

#include "game_window.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>

struct SDL_Surface;

namespace own_pictures {

// Where the game's files, the player's pictures and ReTricky's own letters
// (large.png, medium.png and small.png) are. Call before the game starts.
void setFolders(const std::filesystem::path& gameData, const std::filesystem::path& players,
                const std::filesystem::path& letters);

// Which are shown: pictures, letters or both. Can be changed at any time.
void setShown(bool pictures, bool letters);

// The picture to show for one of the game's, known by the hash of its
// contents, or null if there is none, it is still being read, or its kind is not shown. Reads files
// on a thread of its own and looks for changes about once a second, so a file that is saved again
// shows a moment later. Call for each menu and HUD draw, always from the thread that draws.
std::shared_ptr<const game_window::TextureImage> replacementFor(std::uint64_t contentHash);

// Reads a picture file and adds its smaller mip levels. smallestWidth is where
// those stop: the width of the game's own picture. Nothing if it cannot be
// used; the log says why.
std::optional<game_window::TextureImage> read(const std::filesystem::path& file,
                                              std::uint32_t smallestWidth);

// The same for a picture that has been read already, of any shape. picture must be
// SDL_PIXELFORMAT_RGBA32.
game_window::TextureImage withSmallerLevels(const SDL_Surface& picture,
                                            std::uint32_t smallestWidth);

// Saves the game's own pictures in the folder "originals" beside the player's,
// under the names theirs need. Files already there are left alone. Returns
// whether all could be saved.
bool saveOriginals(const std::filesystem::path& gameData, const std::filesystem::path& pictures);

} // namespace own_pictures
