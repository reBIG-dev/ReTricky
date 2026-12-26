// The launcher's background: ReTricky's own pictures (assets/backgrounds) take
// turns filling the window, a different one each time the launcher opens.
//
// Pictures of the player's own in the theme folder (user-data/theme) are used
// instead where they exist: those in theme/backgrounds take turns in the same
// way, and characters.png stands at the bottom right. Without any picture, an
// orange sky with light streaks and big faint snowflakes is drawn by code.
#pragma once

#include "bar_colours.h"

#include <SDL3/SDL.h>

#include <filesystem>

namespace retricky::launcher {

class LauncherArt {
  public:
    // background: the picture to fill the window with, or empty to draw the
    // launcher's own.
    LauncherArt(SDL_Renderer* renderer, const std::filesystem::path& background,
                const std::filesystem::path& themeFolder);
    ~LauncherArt();

    LauncherArt(const LauncherArt&) = delete;
    LauncherArt& operator=(const LauncherArt&) = delete;

    // Draws the background over the whole window (width x height pixels).
    void draw(float width, float height);

    // The colour the background mostly has.
    MainColour mainColour() const {
        return mainColour_;
    }

  private:
    void drawSky(float width, float height);
    void drawStreaks(float width, float height);
    void drawSnowflake(float x, float y, float size, float alpha);

    SDL_Renderer* renderer_;
    MainColour mainColour_ = {28, 1};   // Of the launcher's own orange background.
    SDL_Texture* background_ = nullptr; // Empty to draw one by code.
    SDL_Texture* characters_ = nullptr; // From the theme folder, if there.
};

// The next background picture in turn (PNG or BMP): the player's own from
// theme/backgrounds and theme/background.png, or else ReTricky's from
// shippedBackgrounds. Empty if there are none at all. Which one comes next is kept
// in the state file.
std::filesystem::path nextBackground(const std::filesystem::path& themeFolder,
                                     const std::filesystem::path& shippedBackgrounds,
                                     const std::filesystem::path& stateFile);

} // namespace retricky::launcher
