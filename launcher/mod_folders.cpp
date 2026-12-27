#include "mod_folders.h"

#include <fstream>
#include <system_error>

namespace retricky::launcher {

namespace {

// In small letters everywhere, as Linux tells "UI" from "ui".
constexpr const char* kFolders[] = {"maps", "skins", "boards", "music", "ui/title"};

constexpr const char* kReadme =
    R"(ReTricky mods

ui/title   Your own title screen: put a picture here named titlescreen.png.
           A picture in the shape of your screen fills it, such as 1920 x 1080
           on a 16:9 screen. "Title screen artwork" must be on in the settings.

These are for later versions of ReTricky, which does not read them yet:

maps       Maps
skins      Outfits for the riders
boards     Boards
music      Music

Updates of ReTricky leave your mods alone.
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
