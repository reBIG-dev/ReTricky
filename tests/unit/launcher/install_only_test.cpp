// Checks what installing without a window says to the program that started it. Installing
// for real needs the player's disc, so that is not done here.

#include "install_only.h"

#include "simple_test.h"
#include "test_disc_builder.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

using retricky::launcher::installOnly;
namespace fs = std::filesystem;

namespace {

fs::path emptyFolder(const std::string& name) {
    const fs::path folder = fs::temp_directory_path() / "retricky-install-only-test" / name;
    fs::remove_all(folder);
    fs::create_directories(folder);
    return folder;
}

void addDiscFiles(const fs::path& folder) {
    fs::create_directories(folder / "game-data");
    std::ofstream(folder / "game-data" / "default.xbe") << "x";
}

} // namespace

void needsADiscImageTheFirstTime() {
    const fs::path folder = emptyFolder("no-disc");
    std::ostringstream output;
    CHECK_EQUAL(installOnly(folder, folder, "", output), 1);
    CHECK(output.str().starts_with("Choose the image"));
}

void anotherGamesDiscIsAWrongInput() {
    const fs::path folder = emptyFolder("other-game");
    test_disc::Directory root;
    root.files = {{"default.xbe", "another game"}};
    CHECK(test_disc::Builder(0).write(root, folder / "disc.iso"));

    std::ostringstream output;
    CHECK_EQUAL(installOnly(folder, folder, folder / "disc.iso", output), 1);
    CHECK(output.str().starts_with("progress 0.01 Checking your copy\nwrong-input game This disc"));
    CHECK(!fs::exists(folder / "game-data"));
    CHECK(!fs::exists(folder / "game-data.importing"));
}

void aFileThatIsNoDiscIsAWrongInput() {
    const fs::path folder = emptyFolder("no-image");
    std::ofstream(folder / "notes.iso") << "hello";
    std::ostringstream output;
    CHECK_EQUAL(installOnly(folder, folder, folder / "notes.iso", output), 1);
    CHECK(output.str().find("\nwrong-input game ") != std::string::npos);
}

// Also without the disc image, and with one that is no longer there.
void anInstalledGameIsLeftAsItIs() {
    const fs::path folder = emptyFolder("installed");
    addDiscFiles(folder);
    for (const fs::path& image : {fs::path(), folder / "gone.iso"}) {
        std::ostringstream output;
        CHECK_EQUAL(installOnly(folder, folder, image, output), 0);
        CHECK_EQUAL(output.str(), std::string("progress 1 Already built\n"));
    }
}

int main() {
    RUN_TEST(needsADiscImageTheFirstTime);
    RUN_TEST(anotherGamesDiscIsAWrongInput);
    RUN_TEST(aFileThatIsNoDiscIsAWrongInput);
    RUN_TEST(anInstalledGameIsLeftAsItIs);
    return simple_test::finish();
}
