// The controller the player has, in the game's own pictures.
//
// The game shows an Xbox controller and its buttons: in its menus, its lessons
// and tips, and on the Configure Controller, Basic Controls and loading
// screens. All of them come from a few textures, each a sheet with many small
// pictures. When the player has chosen another controller (the controller
// profile, see docs/launcher.md), ReTricky draws that one's pictures over the
// Xbox's in a copy of the sheet, and the game shows them without knowing.
//
// The pictures are the ones the settings screens use (assets/icons, through
// retricky/input/button_icons.h). A profile without pictures of its own leaves
// the game's buttons as they are. Every controller has the PS2 version's
// controls (shoulder_grabs.h), so where the game draws lines to the Xbox
// controller's buttons, ReTricky draws its own.
#pragma once

#include "game_window.h"

#include "retricky/settings/controls.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>

namespace controller_pictures {

// The textures with pictures of the controller.
enum class Sheet {
    kRace,          // hudgame.xsh, "hud1": the buttons only.
    kLesson,        // hudtrick.xsh, "hud1": a controller to mark buttons on.
    kTips,          // hud.xsh, "xbox": the same, arranged differently.
    kMenus,         // fe_1.xsh, "xbox": with the Configure Controller screen's.
    kLoading,       // loading.xsh, "lcon": the controller while a lesson loads.
    kBasicControls, // splash.xsh, "cont": the whole screen.
};

// A redrawn sheet is this many times as wide and high as the game's, and has
// this many mip levels.
constexpr std::uint32_t kEnlarged = 8;
constexpr std::uint32_t kLevels = 5;
// The same for a smaller one, which is drawn at once and shown until the large one is
// done.
constexpr std::uint32_t kQuickEnlarged = 4;
constexpr std::uint32_t kQuickLevels = 4;

struct Point {
    float x = 0;
    float y = 0;
};

struct Area {
    float left = std::numeric_limits<float>::max();
    float top = std::numeric_limits<float>::max();
    float right = std::numeric_limits<float>::lowest();
    float bottom = std::numeric_limits<float>::lowest();

    void add(float x, float y) {
        left = std::min(left, x);
        top = std::min(top, y);
        right = std::max(right, x);
        bottom = std::max(bottom, y);
    }
    float width() const {
        return right - left;
    }
    float height() const {
        return bottom - top;
    }
    Point middle() const {
        return {(left + right) / 2, (top + bottom) / 2};
    }
};

// The folders with the pictures and with the files from the player's disc. Call
// once, before the game starts.
void setFolders(const std::filesystem::path& icons, const std::filesystem::path& gameData);

// The controller to show, such as "ps2". Can change while the game runs.
void setProfile(const std::string& profile);

// A number that changes whenever the player chooses another controller, so
// that sheets are redrawn.
std::uint32_t choice();

// Whether the chosen controller has pictures to put in the game's.
bool hasPictures();

// Whether redraw changes this sheet for the chosen controller.
bool isRedrawn(Sheet sheet);

// The sheet with these contents, by their hash (see content_hash.h).
std::optional<Sheet> sheetWithHash(std::uint64_t contentHash);

// Draws the chosen controller's pictures over a sheet. The image has the game's
// pixels, but already the size, so many times the game's, and the number of levels
// that it gets. With kEnlarged it takes a moment: call it on a texture_decoder thread.
void redraw(Sheet sheet, game_window::TextureImage& image, std::uint32_t times);

// A button on a sheet, as the chosen controller has it.
struct Button {
    enum class Kind {
        kOther,    // The D-pad, a stick, Start or Back.
        kFace,     // A, B, X or Y.
        kShoulder, // The triggers, White and Black.
    };
    Kind kind = Kind::kOther;
    Area seen;            // What is seen of it on the sheet (0 to 1).
    bool redrawn = false; // It is not the Xbox's.
    // For A, B, X and Y.
    std::optional<retricky::settings::Control> face;
};

// The button that such a picture shows, with its place on the sheet (0 to 1),
// if it is one. shown is the sheet as it is drawn with, and isOwnSheet whether that is
// the player's own version of the whole sheet (see own_pictures.h). Called by the
// game's drawing thread only.
std::optional<Button> buttonAt(Sheet sheet, const Area& onSheet,
                               const std::shared_ptr<const game_window::TextureImage>& shown,
                               bool isOwnSheet);

// How far it is on a sheet (0 to 1) from one of A, B, X and Y to another.
Point fromTo(Sheet sheet, retricky::settings::Control from, retricky::settings::Control to);

// Whether the game marks buttons on this sheet's controller.
bool hasMarks(Sheet sheet);

// Call for each picture the game draws from such a sheet, with its place on
// the sheet (0 to 1) and on the screen. If it is a mark, says how far to move
// it, from the button on the Xbox controller to the one on the chosen
// controller; otherwise nowhere.
Point markMove(const Area& onSheet, const Area& onScreen);

} // namespace controller_pictures
