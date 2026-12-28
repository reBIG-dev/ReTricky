// See wrapped_functions.h.

#include "wrapped_functions.h"

#include "custom_maps.h"
#include "custom_textures.h"
#include "game_call.h"
#include "game_menus.h"
#include "r3_menu.h"

extern "C" void retricky_run_wrapped_function(std::uint32_t address,
                                              RetrickyGuestFunction original) {
    if (address == game_menus::kFindText) {
        game_menus::findText(original);
        return;
    }

    if (address == game_menus::kUpdateMenu) {
        r3_menu::menuRuns(GameCall().ecx());
    } else if (address == game_menus::kShowPrompts) {
        const std::uint32_t menu = GameCall().ecx();
        r3_menu::hidePrompt(menu);
        custom_maps::menuIsShown(menu);
        custom_textures::menuIsShown(menu);
    }

    if (!custom_textures::runInstead(address, original) &&
        !custom_maps::runInstead(address, original)) {
        original();
    }
}
