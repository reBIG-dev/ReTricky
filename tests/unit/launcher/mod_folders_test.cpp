#include "mod_folders.h"

#include "simple_test.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace retricky::launcher;

namespace {

const std::filesystem::path kWork =
    std::filesystem::temp_directory_path() / "retricky-mod-folders-test";
const std::filesystem::path kMods = kWork / "mods";

std::string read(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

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

void bringsReTrickysCameraPresets() {
    const std::filesystem::path camera = kMods / "ui" / "camera";
    const std::filesystem::path own = camera / "ReTricky" / "ssx-2000.toml";
    const std::string shipped =
        read(std::filesystem::path(RETRICKY_CAMERA_PRESETS) / "ssx-2000.toml");
    CHECK(!shipped.empty());

    std::filesystem::remove_all(camera);
    makeModFolders(kMods);
    CHECK_EQUAL(read(own), shipped);

    // An older version is replaced. The player's files stay, also one of the same name.
    std::ofstream(own) << "older";
    std::ofstream(camera / "ssx-2000.toml") << "the player's";
    std::ofstream(camera / "mine.toml") << "the player's";
    std::ofstream(camera / "ReTricky" / "mine.toml") << "the player's";
    makeModFolders(kMods);
    CHECK_EQUAL(read(own), shipped);
    CHECK_EQUAL(read(camera / "ssx-2000.toml"), std::string("the player's"));
    CHECK_EQUAL(read(camera / "mine.toml"), std::string("the player's"));
    CHECK_EQUAL(read(camera / "ReTricky" / "mine.toml"), std::string("the player's"));
}

int main() {
    std::filesystem::remove_all(kWork);
    RUN_TEST(makesAFolderForEachKindOfMod);
    RUN_TEST(keepsThePlayersMods);
    RUN_TEST(bringsReTrickysCameraPresets);
    std::filesystem::remove_all(kWork);
    return simple_test::finish();
}
