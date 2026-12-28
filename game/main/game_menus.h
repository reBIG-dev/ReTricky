// The game's menus, for what ReTricky adds to them (custom_maps.h, custom_textures.h).
//
// A menu is an object of the game's that starts with the address of its table of methods.
// Select Venue, the outfits and the boards are all of one kind: each has a list with a line
// of text for every venue, outfit or board, one of which is in view, and a list of button
// prompts.
//
// Call all of this on the game's threads only, one of which runs at a time.
#pragma once

#include "retricky/core/guest_memory.h"
#include "retricky/kernel/lifted_code_hooks.h"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string_view>

namespace game_menus {

// ---- The game's functions and objects ----

// Those that ReTricky runs something around (WRAPPED_FUNCTIONS in tools/lifter/lift.py).
constexpr std::uint32_t kShowPrompts = 0x00085000;
constexpr std::uint32_t kUpdateMenu = 0x00085D50;
constexpr std::uint32_t kMakePrompts = 0x00086170;
constexpr std::uint32_t kDrawText = 0x000A68B0;
constexpr std::uint32_t kFindText = 0x0014FEC0;

// What the game's main object has.
constexpr std::uint32_t kRenderer = 0x720;
constexpr std::uint32_t kMenus = 0x730;

// A menu.
constexpr std::uint32_t kTitleList = 0x34;
constexpr std::uint32_t kPrompts = 0x40;

// A line of text.
constexpr std::uint32_t kLineVisible = 0x11;
constexpr std::uint32_t kLineLeft = 0x70;
constexpr std::uint32_t kLetterSize = 0xF8;
constexpr std::uint32_t kLineText = 0x104;

// ---- Reading, writing and calling the game ----

retricky::core::GuestMemory& memory();

// The number at this place in an object, or 0 if there is no object.
std::uint32_t at(std::uint32_t object, std::uint32_t place);
// The same in the game's main object.
std::uint32_t inGame(std::uint32_t place);

float readFloat(std::uint32_t address);
void writeFloat(std::uint32_t address, float value);

// Calls one of the game's methods and leaves the registers as they were.
std::uint32_t callMethod(std::uint32_t function, std::uint32_t object,
                         std::initializer_list<std::uint32_t> arguments);

// The same for the method at this place in the object's table.
void callFromTable(std::uint32_t object, std::uint32_t place, std::uint32_t argument);

// Whose menu this is: 0 or, for the second player, 1. Nothing if it is no one's own.
constexpr std::size_t kPlayers = 2;
std::optional<std::size_t> playerOf(std::uint32_t menu);

// ---- Lines of text ----

// The line of what is in view: a venue, an outfit or a board. 0 if there is none.
std::uint32_t lineInView(std::uint32_t menu);

// Which of the menu's lines this is, from 0, if it is one of the first so many.
std::optional<int> numberOf(std::uint32_t line, int count);

// How wide a text is in this line's letters, or 0 if that is not known.
float widthOf(std::uint32_t line, std::uint32_t text);

// Shows the text at this address, which the line reads from there from then on.
void setText(std::uint32_t line, std::uint32_t text);

// Memory of the game's for a text of ReTricky's.
class TextInGame {
  public:
    // Not before the game has started.
    std::uint32_t address();

    // In the characters of the game's letters. A text that is too long is cut short.
    void write(std::string_view text);
    // As in the language file: two bytes for a character.
    void writeWide(std::string_view text);

  private:
    std::uint32_t address_ = 0;
};

// ---- Texts with a number ----

// The menus know most texts by their number in the language file. These are ReTricky's
// own, with numbers past those in the file.
enum class OwnText : std::uint32_t {
    kPrompt = 0x7F00,      // Beside R3.
    kDescription = 0x7F01, // Of a custom map.
};
void writeOwnText(OwnText text, std::string_view words);

// In place of the game's kFindText: gives it a text of ReTricky's if it asks for one.
void findText(RetrickyGuestFunction original);

} // namespace game_menus
