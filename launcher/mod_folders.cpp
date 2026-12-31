#include "mod_folders.h"

#include <fstream>
#include <system_error>

namespace retricky::launcher {

namespace {

// In small letters everywhere, as Linux tells "UI" from "ui".
constexpr const char* kFolders[] = {"texturepacks", "maps",     "skins",    "boards",
                                    "music",        "ui/title", "ui/camera"};

constexpr const char* kReadme =
    R"(ReTricky mods

texturepacks   HD texture packs. Unzip a pack and put its folder in here, such as
               texturepacks/Bl4ckH4nd. Then choose it in the settings, under
               Graphics, Texture Pack. You can have several and switch between them.

ui/title       Your own title screen: put a PNG picture here, such as
               titlescreen.png. A picture in the shape of your screen fills it,
               such as 1920 x 1080 on a 16:9 screen. If there are several, choose
               one in the launcher, under Mods, UI, or let them take turns.
               Those from the Community page get a folder of their own in here.

ui/camera      Other cameras for races: put a preset's file here, such as
               my-cameras.toml. Then choose it in the settings, under Gameplay,
               Camera Presets. That list has those that are switched on in the
               launcher, under Mods, UI. A preset can also have a folder of its
               own in here, with a preview.png that the launcher shows. Those
               from the Community page do. To make one of your own, see
               docs/game/camera-presets.md on ReTricky's GitHub page.

ui/letters     ReTricky's own letters for the menus and the race HUD, in the folder
               ReTricky. Updates replace them. To show others, put your large.png,
               medium.png and small.png in user-data/pictures/letters instead.

Map support and texture support come in v2.0. You can put these in now, each in a folder
of its own, and switch them on and off in the launcher, under Mods. They will not show in
the game until then:

maps           Maps
skins          Outfits for the riders
boards         Boards
ui             Other mods for the menus and the race HUD

music          Music. For a later version too.

Updates of ReTricky leave your own mods alone.
)";

} // namespace

void makeModFolders(const std::filesystem::path& mods) {
    std::error_code ignored;
    for (const char* folder : kFolders) {
        std::filesystem::create_directories(mods / folder, ignored);
    }
    // Written every time, so that an update brings its own version.
    std::ofstream(mods / "README.txt") << kReadme;
}

} // namespace retricky::launcher
