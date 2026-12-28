// Custom textures: outfits, boards and menu pictures of the player's own, from the mods
// folder (custom_texture_packages.h).
//
// On the outfit and the board screen, a fourth prompt with R3 opens a list of the packages
// for the outfit or board in view (r3_menu.h). Moving through the list shows each one on
// the rider at once. The one picked is used from then on, in the menus and in races, and
// its name takes the place of the game's. Packages for the menus are used without choosing
// them in the game. Nothing on the disc changes: the pictures are swapped as they are drawn.
//
// Only packages that are on in the launcher are there. Those that take turns are put on the
// riders one after the other, another one each time the game starts.
//
// Without any packages, the game is left as it is. See docs/game/custom-textures.md.
#pragma once

#include "game_window.h"

#include "retricky/kernel/lifted_code_hooks.h"
#include "retricky/modding/mod_choices.h"

#include <cstdint>
#include <filesystem>
#include <memory>

namespace custom_textures {

// Looks for the packages in the mods folder. Call once, before the game starts.
void prepare(const std::filesystem::path& mods, mod_choices::Choices& modChoices);

// For the functions of the game that ReTricky runs something around (see
// wrapped_functions.h). Returns false if this is not for custom textures, and the game's
// own still has to be run.
bool runInstead(std::uint32_t function, RetrickyGuestFunction original);

// A menu, this one, shows its button prompts. If it takes the place of the outfit or board
// screen, what is known of that screen is gone with it.
void menuIsShown(std::uint32_t menu);

// Call on the game's thread at the end of each frame. Draws the list if it is open.
// menuZoom: how much larger the menus are shown, from the middle of the screen.
void drawList(float menuZoom);

// Whether there are any packages. If not, there is nothing to look up.
bool hasPackages();

// The picture in place of the game's with this hash of its full-size pixels (see
// content_hash.h) and this size, or null.
std::shared_ptr<const game_window::TextureImage>
replacementFor(std::uint64_t hash, std::uint32_t width, std::uint32_t height);

} // namespace custom_textures
