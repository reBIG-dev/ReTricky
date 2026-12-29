// Tells the launcher what the player is doing, for it to show on Discord (docs/discord.md).
#pragma once

#include <filesystem>

namespace now_playing {

// The user-data folder in use. Call before the game starts.
void setFolder(const std::filesystem::path& userData);

// Whether the player wants it shown. Can change while the game runs.
void setOn(bool on);

// Called on the game's thread before each frame.
void applyEachFrame();

} // namespace now_playing
