// Custom maps, from mods/maps, on the game's Select Venue screen.
//
// A fourth prompt there, "custom maps" with R3, opens a list of the player's maps
// (custom_map_list.h). The one picked takes the place of the venue in view: its title,
// description, author and picture are shown, and it is raced in that venue's place, with
// the venue's sky, sounds and music. Nothing on the disc changes: for that race the game
// reads the map's archive where it asks for the venue's. Records are kept apart
// (custom_map_records.h).
//
// Maps can be raced in single events and in practice, not in World Circuit. Without
// any maps, the game is left as it is. See docs/game/custom-maps.md.
#pragma once

#include "game_window.h"

#include "retricky/kernel/lifted_code_hooks.h"

#include <cstdint>
#include <filesystem>
#include <memory>

namespace custom_maps {

struct Folders {
    std::filesystem::path maps;     // The player's maps.
    std::filesystem::path pictures; // ReTricky's pictures for the list and the prompt.
    std::filesystem::path gameData; // The files from the disc.
    std::filesystem::path copy;     // Where the map being raced is prepared for the game.
};

// Looks for the player's maps. Call once, before the game starts.
void prepare(const Folders& folders);

// For the functions of the game that ReTricky runs something around (see
// wrapped_functions.h). Returns false if this is none of those for custom maps, and the
// game's own still has to be run.
bool runInstead(std::uint32_t function, RetrickyGuestFunction original);

// Draws the list of maps if it is open. Call on the game's thread at the end of each
// frame. menuZoom: how much larger the menus are shown, from the middle of the screen.
void drawList(float menuZoom);

// The picture to show in place of the game's texture with its pixels at this address, or
// null. For the venue's screen, whose video gives way to the picture of the map picked.
std::shared_ptr<const game_window::TextureImage> pictureInPlaceOf(std::uint32_t pixels);

// Whether Select Venue shows the "custom maps" prompt, below its own three.
bool promptIsShown();

// The game shows the left stick for the "custom maps" prompt, from its sheet of menu
// pictures. This is such a sheet with only R3 on it, in the same place, or null if
// the prompt is not shown.
std::shared_ptr<const game_window::TextureImage> promptSheet();

} // namespace custom_maps
