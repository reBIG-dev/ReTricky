#include "retricky/settings/players_files.h"

#include "simple_test.h"

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

using retricky::settings::findPlayersFiles;
using retricky::settings::mapsFolder;
using retricky::settings::PlayersFiles;
using retricky::settings::titlePictureFor;

namespace {

const std::filesystem::path game =
    std::filesystem::temp_directory_path() / "retricky_players_files_test";
const std::filesystem::path userData = game / "user-data";

void addFile(const std::filesystem::path& file) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file) << "a picture";
}

void nothingIsFoundAtFirst() {
    const PlayersFiles files = findPlayersFiles(userData);
    CHECK(files.texturePacks.empty());
    CHECK(files.titlePictures.empty());
}

void findsPacksAndTitlePicturesInMods() {
    addFile(game / "mods/texturepacks/Mine/0123456789abcdef.png");
    addFile(game / "mods/ui/title/Another.PNG");
    addFile(game / "mods/ui/title/titlescreen.png");
    addFile(game / "mods/ui/title/notes.txt");
    const PlayersFiles files = findPlayersFiles(userData);
    CHECK(files.texturePacks == std::vector<std::string>({"Mine"}));
    CHECK(files.titlePictures == std::vector<std::string>({"titlescreen.png", "Another.PNG"}));
}

void mapsAreInModsToo() {
    CHECK(mapsFolder(userData).lexically_normal() == (game / "mods/maps").lexically_normal());
}

void theTitlePictureIsTheChosenOneOrTheFirst() {
    const std::vector<std::string> pictures = {"titlescreen.png", "two.png"};
    CHECK(titlePictureFor("", pictures) == "titlescreen.png");
    CHECK(titlePictureFor("two.png", pictures) == "two.png");
    CHECK(titlePictureFor("gone.png", pictures) == "titlescreen.png");
    CHECK(titlePictureFor("off", pictures) == std::nullopt);
    CHECK(titlePictureFor("retricky", pictures) == std::nullopt);
    CHECK(titlePictureFor("", {}) == std::nullopt);
}

} // namespace

int main() {
    std::filesystem::remove_all(game);
    RUN_TEST(nothingIsFoundAtFirst);
    RUN_TEST(findsPacksAndTitlePicturesInMods);
    RUN_TEST(mapsAreInModsToo);
    RUN_TEST(theTitlePictureIsTheChosenOneOrTheFirst);
    std::filesystem::remove_all(game);
    return simple_test::finish();
}
