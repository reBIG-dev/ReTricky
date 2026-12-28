#include "mod_folders.h"

#include <fstream>
#include <system_error>

namespace retricky::launcher {

namespace {

// In small letters everywhere, as Linux tells "UI" from "ui".
constexpr const char* kFolders[] = {"texturepacks", "maps",  "skins",   "boards",
                                    "packs",        "music", "ui/title"};

constexpr const char* kReadme =
    R"(ReTricky mods

texturepacks   HD texture packs. Unzip a pack and put its folder in here, such as
               texturepacks/Bl4ckH4nd. Then choose it in the settings, under
               Graphics, Texture Pack. You can have several and switch between them.

maps           Custom maps, each in a folder of its own, such as maps/SLAW-TRACKED
               with custom.big, Slopesmith.json and preview.png in it. To race one,
               press the right stick (R3) on Select Venue, or M on the keyboard.

skins          Outfits for the riders, each in a folder of its own with texture.json
               in it. To choose one, press the right stick (R3) on the outfit
               screen, or M on the keyboard.

boards         Boards, chosen in the same way on the board screen.

packs          Packages with several outfits and boards.

ui             Pictures for the menus and the race HUD, each package in a folder of
               its own with texture.json in it. One is on at a time.

ui/title       Your own title screen: put a PNG picture here, such as
               titlescreen.png. A picture in the shape of your screen fills it,
               such as 1920 x 1080 on a 16:9 screen. If there are several, choose
               one under Graphics, Title Screen Artwork.

ui/letters     ReTricky's own letters for the menus and the race HUD, in the folder
               ReTricky. Updates replace them. To show others, put your large.png,
               medium.png and small.png in user-data/pictures/letters instead.

music          For a later version of ReTricky, which does not read it yet.

Switch mods on and off in the launcher, under Mods. There you can also set several UI
mods in rotation, so that another one is used each time the game starts.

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
