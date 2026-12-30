#include "mod_folders.h"

#include "shipped_presets.h" // Made from assets/camera-presets (cmake/EmbedFiles.cmake).

#include <fstream>
#include <iterator>
#include <string>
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
               one under Graphics, Title Screen Artwork.

ui/camera      Other cameras for races: put a preset's file here, such as
               my-cameras.toml. Then choose it in the settings, under Gameplay,
               Camera Presets. The folder ReTricky has those that come with it,
               which the launcher writes again each time. To make one of your own, see
               docs/game/camera-presets.md on ReTricky's GitHub page.

ui/letters     ReTricky's own letters for the menus and the race HUD, in the folder
               ReTricky. Updates replace them. To show others, put your large.png,
               medium.png and small.png in user-data/pictures/letters instead.

These are for later versions of ReTricky, which does not read them yet:

maps           Maps
skins          Outfits for the riders
boards         Boards
music          Music

Updates of ReTricky leave your own mods alone.
)";

// Writes one of ReTricky's own files, unless it is there already as it should be.
void writeOwnFile(const std::filesystem::path& path, const std::string& contents) {
    std::ifstream old(path, std::ios::binary);
    if (old && std::string(std::istreambuf_iterator<char>(old), {}) == contents) {
        return;
    }
    old.close();
    std::ofstream(path, std::ios::binary) << contents;
}

} // namespace

void makeModFolders(const std::filesystem::path& mods) {
    std::error_code ignored;
    for (const char* folder : kFolders) {
        std::filesystem::create_directories(mods / folder, ignored);
    }
    // The first SSX's cameras. The launcher brings them itself, as the launcher of version
    // 1.0 leaves them out when it puts an update in place.
    const std::filesystem::path presets = mods / "ui" / "camera" / "ReTricky";
    std::filesystem::create_directories(presets, ignored);
    writeOwnFile(presets / "ssx-2000.toml",
                 std::string(std::begin(ssx_2000_toml), std::end(ssx_2000_toml)));

    // Written every time, so that an update brings its own version.
    std::ofstream(mods / "README.txt") << kReadme;
}

} // namespace retricky::launcher
