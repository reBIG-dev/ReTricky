#include "retricky/kernel/file_system.h"

#include "simple_test.h"

#include <fstream>

using namespace retricky::kernel;
namespace fs = std::filesystem;

namespace {

// A fresh folder with a small fake disc and an empty user-data folder:
//   disc/Data/Config/Game.cfg
//   disc/default.xbe
struct TestFolders {
    fs::path root = fs::temp_directory_path() / "retricky_file_system_test";
    fs::path disc = root / "disc";
    fs::path userData = root / "user-data";

    TestFolders() {
        fs::remove_all(root);
        fs::create_directories(disc / "Data" / "Config");
        std::ofstream(disc / "Data" / "Config" / "Game.cfg") << "config";
        std::ofstream(disc / "default.xbe") << "xbe";
    }
    ~TestFolders() {
        std::error_code error;
        fs::remove_all(root, error);
    }
};

} // namespace

void matchesWildcards() {
    CHECK(matchesWildcard("game.cfg", ""));
    CHECK(matchesWildcard("game.cfg", "*"));
    CHECK(matchesWildcard("game.cfg", "*.*"));
    CHECK(matchesWildcard("GAME.CFG", "game.cfg"));
    CHECK(matchesWildcard("game.cfg", "*.CFG"));
    CHECK(matchesWildcard("game.cfg", "g?me*"));
    CHECK(matchesWildcard("save01", "save*1"));
    CHECK(!matchesWildcard("game.cfg", "*.big"));
    CHECK(!matchesWildcard("game", "game?"));
}

void resolvesDiscPathsIgnoringCase() {
    TestFolders folders;
    FileSystem fileSystem;
    fileSystem.mount(folders.disc, folders.userData);

    const auto viaDevice = fileSystem.resolve("\\Device\\CdRom0\\DATA\\config\\game.CFG");
    CHECK(viaDevice.has_value());
    CHECK(viaDevice->hostPath == folders.disc / "Data" / "Config" / "Game.cfg");
    CHECK(viaDevice->readOnly);
    CHECK(!viaDevice->isDeviceRoot);

    // D: is linked to the disc, as on the console.
    const auto viaDrive = fileSystem.resolve("\\??\\d:\\data\\config\\game.cfg");
    CHECK(viaDrive.has_value());
    CHECK(viaDrive->hostPath == folders.disc / "Data" / "Config" / "Game.cfg");

    // Forward slashes, "." and ".." work too.
    const auto messy = fileSystem.resolve("\\??\\D:/data/./sub/../config/game.cfg");
    CHECK(messy.has_value());
    CHECK(messy->hostPath == folders.disc / "Data" / "Config" / "Game.cfg");
}

void keepsNewNamesAsGiven() {
    TestFolders folders;
    FileSystem fileSystem;
    fileSystem.mount(folders.disc, folders.userData);

    const auto newFile = fileSystem.resolve("\\Device\\CdRom0\\data\\New\\File.txt");
    CHECK(newFile.has_value());
    CHECK(newFile->hostPath == folders.disc / "Data" / "New" / "File.txt");
}

void followsLinksTheGameCreates() {
    TestFolders folders;
    FileSystem fileSystem;
    fileSystem.mount(folders.disc, folders.userData);
    CHECK(fs::is_directory(folders.userData / "harddisk" / "partition1"));

    fileSystem.createSymbolicLink("\\??\\T:", "\\Device\\Harddisk0\\Partition1\\TDATA\\45410004");
    const auto save = fileSystem.resolve("\\??\\t:\\profile.dat");
    CHECK(save.has_value());
    CHECK(save->hostPath ==
          folders.userData / "harddisk" / "partition1" / "TDATA" / "45410004" / "profile.dat");
    CHECK(!save->readOnly);

    CHECK(fileSystem.symbolicLinkTarget("\\??\\T:").has_value());
    CHECK(fileSystem.deleteSymbolicLink("\\??\\t:"));
    CHECK(!fileSystem.resolve("\\??\\T:\\profile.dat").has_value());
}

void findsDeviceRoots() {
    TestFolders folders;
    FileSystem fileSystem;
    fileSystem.mount(folders.disc, folders.userData);

    const auto root = fileSystem.resolve("\\??\\D:");
    CHECK(root.has_value());
    CHECK(root->isDeviceRoot);
    CHECK(root->devicePath == "\\device\\cdrom0");

    // A device whose name starts like another's is not mistaken for it.
    CHECK(!fileSystem.resolve("\\Device\\CdRom01\\x").has_value());
    CHECK(!fileSystem.resolve("\\Device\\Unknown\\x").has_value());
}

void partitionZeroIsARawFile() {
    TestFolders folders;
    FileSystem fileSystem;
    fileSystem.mount(folders.disc, folders.userData);

    const auto raw = fileSystem.resolve("\\Device\\Harddisk0\\Partition0");
    CHECK(raw.has_value());
    CHECK(raw->isRawDevice);
    CHECK_EQUAL(fs::file_size(raw->hostPath), std::uintmax_t(0x80000));
    CHECK(!fileSystem.resolve("\\Device\\Harddisk0\\Partition0\\x").has_value());
}

void readsAnotherFileInAFilesPlace() {
    TestFolders folders;
    FileSystem fileSystem;
    fileSystem.mount(folders.disc, folders.userData);
    const fs::path other = folders.root / "course.big";

    // Whichever way the game writes the path.
    fileSystem.replaceFile("\\??\\D:\\data/config/game.cfg", other);
    const auto replaced = fileSystem.resolve("\\Device\\CdRom0\\Data\\CONFIG\\Game.cfg");
    CHECK(replaced.has_value() && replaced->hostPath == other);
    const auto beside = fileSystem.resolve("\\??\\D:\\default.xbe");
    CHECK(beside.has_value() && beside->hostPath == folders.disc / "default.xbe");

    fileSystem.removeReplacement("\\??\\d:\\DATA\\config\\game.cfg");
    const auto itself = fileSystem.resolve("\\??\\D:\\data\\config\\game.cfg");
    CHECK(itself.has_value() && itself->hostPath == folders.disc / "Data" / "Config" / "Game.cfg");
}

int main() {
    RUN_TEST(matchesWildcards);
    RUN_TEST(resolvesDiscPathsIgnoringCase);
    RUN_TEST(keepsNewNamesAsGiven);
    RUN_TEST(followsLinksTheGameCreates);
    RUN_TEST(findsDeviceRoots);
    RUN_TEST(partitionZeroIsARawFile);
    RUN_TEST(readsAnotherFileInAFilesPlace);
    return simple_test::finish();
}
