// The launcher's background: an orange sky with light streaks and big faint
// snowflakes, drawn by code so nothing from the game is shipped.
//
// Pictures in the theme folder (user-data/theme) are used instead where they
// exist: background.png fills the window, characters.png stands at the
// bottom right. Both are the player's own files.
#pragma once

#include <SDL3/SDL.h>

#include <filesystem>

namespace retricky::launcher {

class LauncherArt {
  public:
    LauncherArt(SDL_Renderer* renderer, const std::filesystem::path& themeFolder);
    ~LauncherArt();

    LauncherArt(const LauncherArt&) = delete;
    LauncherArt& operator=(const LauncherArt&) = delete;

    // Draws the background over the whole window (width x height pixels).
    void draw(float width, float height);

  private:
    void drawSky(float width, float height);
    void drawStreaks(float width, float height);
    void drawSnowflake(float x, float y, float size, float alpha);

    SDL_Renderer* renderer_;
    SDL_Texture* background_ = nullptr; // From the theme folder, if there.
    SDL_Texture* characters_ = nullptr; // From the theme folder, if there.
};

} // namespace retricky::launcher
