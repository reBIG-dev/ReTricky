#include "race_menus.h"

#include "retricky/core/guest_memory.h"
#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/kernel.h"

#include "simple_test.h"

#include <bit>
#include <cstdint>
#include <vector>

using retricky::core::GuestMemory;

// The game's memory is a stand-in here, and its functions are only noted.
namespace {
GuestMemory* gameMemory = nullptr;
RetrickyRegisters gameRegisters{};

struct Call {
    std::uint32_t function;
    std::uint32_t object;
    std::vector<std::uint32_t> arguments;
};
std::vector<Call> calls;

constexpr std::uint32_t kGame = 0x00300000;
constexpr std::uint32_t kMenu = 0x00301000;
constexpr std::uint32_t kPanelTable = 0x00303000;
constexpr std::uint32_t kControllers = 0x00304000;
constexpr std::uint32_t kController = 0x00305000;
constexpr std::uint32_t kTexts = 0x00306000;
constexpr std::uint32_t kStack = 0x00309000;
constexpr std::uint32_t kBack = 0x00307000; // The text.

constexpr std::uint32_t kAnswered = kController + 0x8;
constexpr std::uint32_t kHeld = kController + 0xC;
constexpr std::uint32_t kKey = kController + 0x28;
constexpr std::uint32_t kOpenedMenus = kMenu + 0x12B0;
constexpr std::uint32_t kInTrickBook = kMenu + 0x12B5;

constexpr std::uint32_t kFindText = 0x0014FEC0;
constexpr std::uint32_t kDrawList = 0x000D06C0;
constexpr std::uint32_t kClosePauseMenu = 0x000D16A0;
constexpr std::uint32_t kB = 0x40;
} // namespace

GuestMemory* retricky::kernel::installedMemory() {
    return gameMemory;
}
extern "C" void retricky_read_registers(RetrickyRegisters* registers) {
    *registers = gameRegisters;
}
extern "C" void retricky_write_registers(const RetrickyRegisters* registers) {
    gameRegisters = *registers;
}
extern "C" std::uint32_t retricky_call_guest_function(std::uint32_t address,
                                                      const std::uint32_t* arguments, int count) {
    calls.push_back({address, gameRegisters.ecx, {arguments, arguments + count}});
    return address == kFindText ? kBack : 0;
}

namespace {

void openThePauseMenu() {
    calls.clear();
    gameRegisters = {};
    gameRegisters.esp = kStack;
    gameMemory->write32(kMenu + 0xE78, kPanelTable);
    gameMemory->write32(kPanelTable + 4, 0x10);
    gameMemory->write32(kMenu + 0xE78 + 0x10 + 0x24, std::bit_cast<std::uint32_t>(140.0f));
    gameMemory->write32(kOpenedMenus, 0);
    gameMemory->write8(kInTrickBook, 0);
    gameMemory->write32(kAnswered, 0);
    gameMemory->write32(kHeld, 0);
    gameMemory->write32(kKey, 0);
}

} // namespace

void aRaceIsNoticed() {
    CHECK(!race_menus::isRaceRunning());
    gameMemory->write32(kGame + 0x72C, 0x00308000);
    CHECK(race_menus::isRaceRunning());
}

void backIsShownInTheCorner() {
    openThePauseMenu();
    retricky_pause_menu_drawn(kMenu);
    CHECK_EQUAL(calls.size(), std::size_t{2});
    CHECK_EQUAL(calls[0].arguments[1], 0x1D2u);
    const Call& list = calls[1];
    CHECK_EQUAL(list.function, kDrawList);
    CHECK_EQUAL(list.object, kMenu + 0xE78 + 0x10);
    CHECK_EQUAL(std::bit_cast<float>(list.arguments[0]), 600.0f);
    CHECK_EQUAL(std::bit_cast<float>(list.arguments[1]), 270.0f); // The panel ends at 310.
    CHECK_EQUAL(gameMemory->read32(list.arguments[4]), kBack);
    CHECK_EQUAL(gameRegisters.esp, kStack);

    // The trick book has its own.
    openThePauseMenu();
    gameMemory->write8(kInTrickBook, 1);
    retricky_pause_menu_drawn(kMenu);
    CHECK(calls.empty());
}

void backClosesThePauseMenu() {
    openThePauseMenu();
    CHECK_EQUAL(retricky_pause_menu_left(kMenu), 0);
    gameMemory->write32(kHeld, kB);
    gameMemory->write32(kKey, 'c');
    CHECK_EQUAL(retricky_pause_menu_left(kMenu), 1);
    CHECK_EQUAL(calls.back().function, kClosePauseMenu);
    CHECK_EQUAL(calls.back().object, kMenu);
    CHECK_EQUAL(gameMemory->read32(kKey), 0u);
    // It is still held, but has been answered.
    CHECK_EQUAL(retricky_pause_menu_left(kMenu), 0);
}

void theGameGoesBackFromOtherMenusItself() {
    openThePauseMenu();
    gameMemory->write32(kHeld, kB);
    gameMemory->write32(kOpenedMenus, 1);
    CHECK_EQUAL(retricky_pause_menu_left(kMenu), 0);
    gameMemory->write32(kOpenedMenus, 0);
    gameMemory->write8(kInTrickBook, 1);
    CHECK_EQUAL(retricky_pause_menu_left(kMenu), 0);
    CHECK_EQUAL(gameMemory->read32(kAnswered), 0u);
    CHECK(calls.empty());
}

int main() {
    GuestMemory memory;
    gameMemory = &memory;
    memory.commit(0x001E3000, 0x1000);
    memory.commit(0x001F8000, 0x1000);
    memory.commit(kGame, 0x10000);
    memory.write32(0x001E3C7C, kGame);
    memory.write32(kGame + 0x28, kControllers);
    memory.write32(kGame + 0x50, kTexts);
    memory.write32(kControllers + 0x14, 1);
    memory.write32(kControllers + 0x18, kController);
    RUN_TEST(aRaceIsNoticed);
    RUN_TEST(backIsShownInTheCorner);
    RUN_TEST(backClosesThePauseMenu);
    RUN_TEST(theGameGoesBackFromOtherMenusItself);
    return simple_test::finish();
}
