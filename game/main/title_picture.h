// A picture file to show on the title screen, in place of the game's own title
// picture and the artwork around it.
//
// It is one PNG file, in mods/ui/title or a UI mod, for the whole view: the logo and riders in
// the middle and the sides of a wide screen (see
// docs/graphics/title-screen-picture.md). Without one, title_filler paints the
// sides itself.
#pragma once

#include "game_window.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace title_picture {

// The part of the title screen's doors that the picture covers, in the
// coordinates title_filler uses: (0, 0) is the top left corner of the closed
// doors, which are 794 x 400.
constexpr float kLeft = -620.0f;
constexpr float kTop = -100.0f;
constexpr float kWidth = 2034.0f;
constexpr float kHeight = 640.0f;

// The picture is cut down the middle, where the doors open. The colours are
// already multiplied by how solid each pixel is.
struct Halves {
    std::shared_ptr<game_window::TextureImage> left;
    std::shared_ptr<game_window::TextureImage> right;
};

// The user-data folder, which the pictures are found from. Call before the game starts.
void setUserData(const std::filesystem::path& folder);

// Which picture to show, as in GameSettings::titleArtwork. Can be changed at any
// time.
void setChoice(const std::string& titleArtwork);

// The picture whose turn it is, for when pictures take turns. Call before the game starts.
void setTurn(const std::string& picture);

// The picture to show, or nothing while there is none. Looks at the files at
// most once a second and reads them on a thread of its own, so a picture that
// is saved again while the title screen shows appears there a moment later.
std::optional<Halves> current();

// Reads a picture file. One in the shape of the template covers all of the part
// above. Any other keeps its own shape and is placed so that it fills a screen of
// that shape. Nothing if the file cannot be used; the log says why.
std::optional<Halves> read(const std::filesystem::path& file);

} // namespace title_picture
