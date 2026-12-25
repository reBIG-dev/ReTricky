// The title BROKEN STATS ENABLED at the top of the screen in a race.
//
// ReTricky draws it over the game's picture, with the large letters of the
// player's own game files, while the riders have broken stats. It does not follow the
// switch in the settings: that counts from the next start or restart, and until then
// nobody should seem to ride without the cheat.
//
// Anything else that ReTricky draws at the top of the screen must stay below the title
// while it shows: bottom() says where that is.
#pragma once

#include "game_pictures.h"
#include "game_window.h"

#include <filesystem>
#include <string_view>
#include <vector>

namespace cheat_title {

// The files from the disc, where the letters are. Call before the game starts.
void setGameData(const std::filesystem::path& gameData);

// Draws the title if it belongs on the screen. Call on the game's thread at the end of
// each frame, so that it lies over all the rest. isLoading: the screen shown while a
// race loads is in front, which has text of its own there.
void draw(bool isLoading);

// How far down the screen the title drawn last reaches, in the game's 480 pixels,
// or 0 if there was none. Whatever else belongs at the top must stay below this.
float bottom();

// The triangles for a line of text in the middle of the screen, its shadow first.
// size: 1 for the size the race HUD has in the game.
std::vector<game_window::Vertex> layOut(const game_pictures::Font& font, std::string_view text,
                                        float size);

} // namespace cheat_title
