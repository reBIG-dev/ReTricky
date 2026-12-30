#include "mod_folders.h"

#include "simple_test.h"

#include <filesystem>
#include <fstream>

using namespace retricky::launcher;

namespace {

const std::filesystem::path kWork =
    std::filesystem::temp_directory_path() / "retricky-mod-folders-test";
const std::filesystem::path kMods = kWork / "mods";

} // namespace

void makesAFolderForEachKindOfMod() {
    makeModFolders(kMods);
    for (const char* folder : {"maps", "skins", "boards", "music", "ui/title", "ui/camera"}) {
        CHECK(std::filesystem::is_directory(kMods / folder));
    }
    CHECK(std::filesystem::file_size(kMods / "README.txt") > 0);
}

void keepsThePlayersMods() {
    const std::filesystem::path picture = kMods / "ui" / "title" / "titlescreen.png";
    std::ofstream(picture) << "a picture";
    makeModFolders(kMods);
    CHECK_EQUAL(std::filesystem::file_size(picture), std::uintmax_t{9});
}

int main() {
    std::filesystem::remove_all(kWork);
    RUN_TEST(makesAFolderForEachKindOfMod);
    RUN_TEST(keepsThePlayersMods);
    std::filesystem::remove_all(kWork);
    return simple_test::finish();
}
