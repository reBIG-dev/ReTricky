// The pictures of a controller's buttons, for the screens where the controls
// are changed. Each controller profile can have its own (assets/icons).
//
// A picture comes from the first of these that has it:
//   1. icons/<the profile's folder>/<name>.png beside the program; some folders
//      have names of their own (see folderNames in button_icons.cpp),
//   2. for an "Alt" profile, the other profile with that controller,
//   3. icons/xbox/<name>.png,
//   4. the player's own copy of the game, which shows the Xbox's buttons in
//      its tutorials. ReTricky does not come with those.
#pragma once

#include "retricky/settings/controls.h"

#include <SDL3/SDL.h>

#include <filesystem>
#include <map>
#include <memory>
#include <string>

namespace retricky::input {

// The name of a control's picture, such as "left_trigger". A stick has one
// for all its directions.
std::string iconName(settings::Control control);

class ButtonIcons {
  public:
    // gameData: the folder with the files from the player's disc.
    // icons: the folder with a folder for each profile.
    ButtonIcons(std::filesystem::path gameData, std::filesystem::path icons);

    // A picture for a profile, such as "ps2"; null if there is none. It stays
    // valid as long as this object.
    SDL_Surface* picture(const std::string& profile, const std::string& name);

    // The name of a control's picture for a profile. That is iconName, unless
    // the profile has a picture for one direction of a stick.
    std::string nameFor(const std::string& profile, settings::Control control);

    // The same as picture, but only if the profile has that picture itself. It can also
    // be one that is no control: "dpad" is all of the D-pad, "controller" the
    // whole controller, and "basic_controls" the game's screen of that name.
    SDL_Surface* ownPicture(const std::string& profile, const std::string& name);

  private:
    struct DestroySurface {
        void operator()(SDL_Surface* surface) const {
            SDL_DestroySurface(surface);
        }
    };
    using Surface = std::unique_ptr<SDL_Surface, DestroySurface>;

    static Surface load(const std::filesystem::path& path);
    static Surface withoutBorder(Surface picture); // Cuts off the empty edges.
    Surface fromFile(const std::string& profile, const std::string& name) const;
    Surface fromGame(const std::string& name);

    std::filesystem::path gameData_;
    std::filesystem::path icons_;
    std::map<std::string, Surface> pictures_; // By "profile/name".
    std::map<std::string, Surface> ownPictures_;
    Surface gameSheet_; // The game's picture with all its buttons.
};

// The folder of button pictures beside the program.
std::filesystem::path iconsFolder();

// Draws a picture in the middle of an area, as large as fits.
void drawFitted(SDL_Surface* picture, SDL_Surface* target, const SDL_Rect& area);

} // namespace retricky::input
