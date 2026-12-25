// A picture file to show on the title screen, in place of the game's own title
// picture and the artwork around it.
//
// It is one PNG file, title-screen.png, for the whole view: the logo and riders
// in the middle and the sides of a wide screen (see
// docs/graphics/title-screen-picture.md). The player's own, in user-data/title,
// comes before the one that comes with ReTricky, in the title folder beside the
// program. Without either, title_filler paints the sides itself.
#pragma once

#include "game_window.h"

#include <filesystem>
#include <memory>
#include <optional>

namespace title_picture {

constexpr const char* kFileName = "title-screen.png";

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

// The folders to look in, the first one first. Call before the game starts.
void setFolders(const std::filesystem::path& players, const std::filesystem::path& included);

// The picture to show, or nothing while there is none. Looks at the files at
// most once a second and reads them on a thread of its own, so a picture that
// is saved again while the title screen shows appears there a moment later.
std::optional<Halves> current();

// Reads a picture file. Nothing if it cannot be used; the log says why.
std::optional<Halves> read(const std::filesystem::path& file);

} // namespace title_picture
