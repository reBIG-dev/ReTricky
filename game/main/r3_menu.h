// What a menu with mods shows for them: a fourth button prompt, with R3, and the list that
// R3 opens. For custom maps (custom_maps.h), outfits and boards (custom_textures.h).
//
// Call all of this on the game's threads only.
#pragma once

#include "game_window.h"
#include "menu_list.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string_view>

namespace r3_menu {

// Where ReTricky's pictures for the prompt and the list are, and the files from the disc.
// Call once, before the game starts.
void setFolders(const std::filesystem::path& pictures, const std::filesystem::path& gameData);

// ---- The button prompts ----

// A menu shows the prompts of its list whose bits are set. The ones with an R3 list have no
// use for the prompt that says "accept" elsewhere, which becomes the one with R3.
constexpr std::uint32_t kMenuPrompts = 0x200A; // Select, previous and options.
constexpr std::uint32_t kListPrompts = 0x000A; // Select and previous, while a list is open.
constexpr std::uint32_t kR3Prompt = 0x4000;

// Gives the menu's fourth prompt R3 and these words, at most 19 letters. Returns whether the
// menu has such a prompt. A menu makes its prompts anew each time it comes back, so call
// this every time they are shown.
bool setUpPrompt(std::uint32_t menu, std::string_view words);

// A menu is about to show its prompts: the one with R3 is not shown until it is set up again.
void hidePrompt(std::uint32_t menu);

// Call each frame of a menu, as going back to an earlier one does not show its prompts
// again: the prompt of the menu before is gone then.
void menuRuns(std::uint32_t menu);

// Shows these prompts of the menu, as the game itself does.
void showPrompts(std::uint32_t menu, std::uint32_t prompts);

// Whether a menu shows the prompt with R3, below its own three.
bool promptIsShown();

// The game shows the left stick for that prompt, from its sheet of menu pictures. This is
// such a sheet with only R3 on it, in the same place, or null if the prompt is not shown.
std::shared_ptr<const game_window::TextureImage> promptSheet();

// ---- What the player presses ----

struct Held {
    bool open = false; // R3.
    bool select = false;
    bool back = false;
    bool up = false;
    bool down = false;
};

// Of every controller and the keyboard.
Held readHeld();

// Up or down: counts once when it is pressed, and again and again while it is held.
class Repeating {
  public:
    // Until it has been let go of, it does not count.
    void ignoreUntilReleased();
    bool counts(bool held);

  private:
    bool held_ = false;
    std::chrono::steady_clock::time_point next_;
};

// ---- The list ----

// The sound of moving through the menu's own list.
void playMoveSound(std::uint32_t menu);

// Adds the list to the frame being drawn, in the letters of this line of text. Works out
// which titles to show; firstRow is the first one shown until now.
void drawList(menu_list::View view, std::uint32_t line, int& firstRow);

// A picture file of any size, as smooth when shown small as when shown large. Null if it
// cannot be read.
std::shared_ptr<const game_window::TextureImage> readPicture(const std::filesystem::path& file);

} // namespace r3_menu
