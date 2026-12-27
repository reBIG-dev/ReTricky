// See race_menus.h.

#include "race_menus.h"

#include "game_call.h"

#include <bit>
#include <cstdint>

namespace {

// The address of the game's main object, and in it those of the race (0 outside
// races) and of the texts.
constexpr std::uint32_t kGame = 0x001E3C7C;
constexpr std::uint32_t kGameRace = 0x72C;
constexpr std::uint32_t kGameTexts = 0x50;
constexpr std::uint32_t kGameControllers = 0x28;

// In the pause menu: how many other menus it has opened, whether it shows the trick
// book, which has a "back" already, and the address of a table that says where the menu's panel is,
// counted from there.
constexpr std::uint32_t kOpenedMenus = 0x12B0;
constexpr std::uint32_t kInTrickBook = 0x12B5;
constexpr std::uint32_t kPanel = 0xE78;
constexpr std::uint32_t kPanelOffset = 0x4;
// In the panel: how high it is, in the game's pixels. It is in the middle of the
// screen.
constexpr std::uint32_t kPanelHeight = 0x24;

// The game's function for the text with a number, and the number of "back".
constexpr std::uint32_t kFindText = 0x0014FEC0;
constexpr std::uint32_t kTextBack = 0x1D2;

// The game's function for a list of texts with a button, a method of the panel. The
// place it takes can be that of the list's bottom right corner. It names the buttons
// by letters: this one is the picture of B.
constexpr std::uint32_t kDrawList = 0x000D06C0;
constexpr std::uint32_t kFromBottomRight = 3;
constexpr std::uint32_t kNoTitle = 0;
constexpr std::uint32_t kNoneChosen = 0xFFFFFFFF;
constexpr std::uint32_t kPictureOfB = 0x62;

// As in the options: how far from the panel's edges, and the size of the letters.
constexpr float kScreenWidth = 640.0f;
constexpr float kScreenHeight = 480.0f;
constexpr float kFromEdge = 40.0f;
constexpr float kLetterSize = 0.73f;

// The game's controllers: how many, and their addresses. In one: the buttons whose
// press has been answered, those held, and the key it stands for in the menus.
constexpr std::uint32_t kControllerCount = 0x14;
constexpr std::uint32_t kFirstController = 0x18;
constexpr std::uint32_t kMostControllers = 4;
constexpr std::uint32_t kAnswered = 0x8;
constexpr std::uint32_t kHeld = 0xC;
constexpr std::uint32_t kKey = 0x28;
constexpr std::uint32_t kB = 0x40;

// The game's functions that close the pause menu, a method of it, and that play the
// sound of going back, a method of the object with this address.
constexpr std::uint32_t kClosePauseMenu = 0x000D16A0;
constexpr std::uint32_t kPlayBackSound = 0x0010EA20;
constexpr std::uint32_t kSounds = 0x001F82F4;

void callMethod(std::uint32_t function, std::uint32_t object) {
    RetrickyRegisters registers{};
    retricky_read_registers(&registers);
    registers.ecx = object;
    retricky_write_registers(&registers);
    retricky_call_guest_function(function, nullptr, 0);
}

} // namespace

namespace race_menus {

bool isRaceRunning() {
    auto& memory = GameCall::memory();
    const std::uint32_t game = memory.read32(kGame);
    return game != 0 && memory.read32(game + kGameRace) != 0;
}

} // namespace race_menus

extern "C" void retricky_pause_menu_drawn(std::uint32_t menu) {
    auto& memory = GameCall::memory();
    if (memory.read8(menu + kInTrickBook) != 0) {
        return;
    }
    RetrickyRegisters before{};
    retricky_read_registers(&before);

    const std::uint32_t panel =
        menu + kPanel + memory.read32(memory.read32(menu + kPanel) + kPanelOffset);
    const float height = std::bit_cast<float>(memory.read32(panel + kPanelHeight));
    const std::uint32_t findText[] = {memory.read32(memory.read32(kGame) + kGameTexts), kTextBack};
    const std::uint32_t text = retricky_call_guest_function(kFindText, findText, 2);

    // The list, of one text, and whether each can be chosen go on the game's stack.
    RetrickyRegisters registers = before;
    registers.ecx = panel;
    registers.esp -= 8;
    const std::uint32_t list = registers.esp;
    const std::uint32_t canBeChosen = list + 4;
    memory.write32(list, text);
    memory.write32(canBeChosen, 1);
    retricky_write_registers(&registers);
    const std::uint32_t drawList[] = {
        std::bit_cast<std::uint32_t>(kScreenWidth - kFromEdge),
        std::bit_cast<std::uint32_t>((kScreenHeight + height) / 2 - kFromEdge),
        kFromBottomRight,
        kNoTitle,
        list,
        1,
        kNoneChosen,
        kPictureOfB,
        std::bit_cast<std::uint32_t>(kLetterSize),
        1, // As the options have it.
        0,
        canBeChosen,
    };

    retricky_call_guest_function(kDrawList, drawList, 12);
    retricky_write_registers(&before);
}

extern "C" int retricky_pause_menu_left(std::uint32_t menu) {
    auto& memory = GameCall::memory();
    if (memory.read8(menu + kInTrickBook) != 0 ||
        std::bit_cast<std::int32_t>(memory.read32(menu + kOpenedMenus)) > 0) {
        return 0; // The game goes back from there itself.
    }

    const std::uint32_t controllers = memory.read32(memory.read32(kGame) + kGameControllers);
    const std::uint32_t count = memory.read32(controllers + kControllerCount);
    for (std::uint32_t i = 0; i < count && i < kMostControllers; ++i) {
        const std::uint32_t controller = memory.read32(controllers + kFirstController + 4 * i);
        const std::uint32_t answered = memory.read32(controller + kAnswered);
        if ((memory.read32(controller + kHeld) & ~answered & kB) == 0) {
            continue;
        }

        RetrickyRegisters before{};
        retricky_read_registers(&before);
        memory.write32(controller + kAnswered, answered | kB);
        callMethod(kPlayBackSound, memory.read32(kSounds));
        callMethod(kClosePauseMenu, menu);
        memory.write32(controller + kKey, 0); // As after "continue".
        retricky_write_registers(&before);
        return 1;
    }

    return 0;
}
