// The game's sheets with pictures of the controller, drawn anew for the chosen
// one while the game goes on.
//
// Drawing one (see controller_pictures.h) takes long: it has 4 million pixels or
// more. So each is drawn twice: small, which takes no longer than a few hundredths of
// a second, and large, on another thread. The small one is shown until the large one
// is done and on the graphics card. The screen never stands still for it, and never
// shows the Xbox's buttons to a player who has chosen others.
#pragma once

#include "controller_pictures.h"
#include "game_window.h"

#include <filesystem>
#include <memory>

namespace controller_sheets {

// Starts drawing the Basic Controls screen, which shows for only a moment, right
// before the first video. Call before the game starts, after the controller has
// been chosen.
void prepareFirstScreen(const std::filesystem::path& gameData);

// The sheet for the chosen controller, with a smaller one to show until it is drawn.
// Kept until another controller is chosen, as the game loads its sheets anew for each
// race. Called by the game's drawing thread only.
std::shared_ptr<const game_window::TextureImage>
redrawn(controller_pictures::Sheet sheet,
        const std::shared_ptr<const game_window::TextureImage>& original);

} // namespace controller_sheets
