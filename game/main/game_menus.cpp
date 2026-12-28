// See game_menus.h.

#include "game_menus.h"

#include "game_call.h"

#include <algorithm>
#include <bit>
#include <unordered_map>

namespace game_menus {
namespace {

constexpr std::uint32_t kGame = 0x001E3C7C;  // Where the address of its main object is.
constexpr std::uint32_t kLineInView = 0x120; // In a menu's list of lines.
constexpr std::uint32_t kLineNumber = 0x4;   // In a line, and the next.
constexpr std::uint32_t kLineFont = 0xF0;
constexpr std::uint32_t kSetLineText = 0xA8; // A method's place in its table.

constexpr std::uint32_t kMeasureText = 0x000C2940; // Of a font: (text, box, letter size)

constexpr std::uint32_t kTextMemory = 0x1000;

std::unordered_map<std::uint32_t, TextInGame> ownTexts;

} // namespace

// ---- Reading, writing and calling the game ----

retricky::core::GuestMemory& memory() {
    return GameCall::memory();
}

std::uint32_t at(std::uint32_t object, std::uint32_t place) {
    return object != 0 ? memory().read32(object + place) : 0;
}

std::uint32_t inGame(std::uint32_t place) {
    return at(memory().read32(kGame), place);
}

float readFloat(std::uint32_t address) {
    return std::bit_cast<float>(memory().read32(address));
}

void writeFloat(std::uint32_t address, float value) {
    memory().write32(address, std::bit_cast<std::uint32_t>(value));
}

std::uint32_t callMethod(std::uint32_t function, std::uint32_t object,
                         std::initializer_list<std::uint32_t> arguments) {
    RetrickyRegisters before{};
    retricky_read_registers(&before);
    RetrickyRegisters registers = before;
    registers.ecx = object;
    retricky_write_registers(&registers);
    const std::uint32_t result = retricky_call_guest_function(function, arguments.begin(),
                                                              static_cast<int>(arguments.size()));
    retricky_write_registers(&before);
    return result;
}

void callFromTable(std::uint32_t object, std::uint32_t place, std::uint32_t argument) {
    if (object != 0) {
        callMethod(at(at(object, 0), place), object, {argument});
    }
}

std::optional<std::size_t> playerOf(std::uint32_t menu) {
    constexpr std::uint32_t kPlayer = 0x27;
    const std::size_t player = memory().read8(menu + kPlayer);
    return player < kPlayers ? std::optional(player) : std::nullopt;
}

// ---- Lines of text ----

std::uint32_t lineInView(std::uint32_t menu) {
    return at(at(menu, kTitleList), kLineInView);
}

std::optional<int> numberOf(std::uint32_t line, int count) {
    const int number = static_cast<int>(at(line, kLineNumber) & 0xFF);
    if (line == 0 || number >= count) {
        return std::nullopt;
    }
    return number;
}

float widthOf(std::uint32_t line, std::uint32_t text) {
    const std::uint32_t font = at(line, kLineFont);
    if (font == 0 || text == 0) {
        return 0;
    }

    // Left, top, right and bottom.
    static TextInGame box;
    callMethod(kMeasureText, font, {text, box.address(), at(line, kLetterSize)});
    const auto left = std::bit_cast<std::int32_t>(memory().read32(box.address()));
    const auto right = std::bit_cast<std::int32_t>(memory().read32(box.address() + 8));
    return static_cast<float>(std::max(right - left, 0));
}

void setText(std::uint32_t line, std::uint32_t text) {
    callFromTable(line, kSetLineText, text);
}

std::uint32_t TextInGame::address() {
    if (address_ == 0) {
        address_ = retricky::kernel::allocateContiguousMemory(kTextMemory);
    }
    return address_;
}

void TextInGame::write(std::string_view text) {
    const std::string_view shown = text.substr(0, 0xFF);
    for (std::uint32_t i = 0; i < shown.size(); ++i) {
        memory().write8(address() + i, static_cast<std::uint8_t>(shown[i]));
    }
    memory().write8(address() + static_cast<std::uint32_t>(shown.size()), 0);
}

void TextInGame::writeWide(std::string_view text) {
    constexpr std::uint32_t kMostCharacters = 1000;
    const std::string_view shown = text.substr(0, kMostCharacters);
    for (std::uint32_t i = 0; i < shown.size(); ++i) {
        memory().write16(address() + 2 * i, static_cast<std::uint8_t>(shown[i]));
    }
    memory().write16(address() + 2 * static_cast<std::uint32_t>(shown.size()), 0);
}

// ---- Texts with a number ----

void writeOwnText(OwnText text, std::string_view words) {
    ownTexts[static_cast<std::uint32_t>(text)].writeWide(words);
}

void findText(RetrickyGuestFunction original) {
    GameCall call;
    const auto own = ownTexts.find(call.argument(1));
    if (own != ownTexts.end()) {
        call.finish(0, own->second.address()); // The caller removes the arguments.
    } else {
        original();
    }
}

} // namespace game_menus
