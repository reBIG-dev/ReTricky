#include "update_files.h"

#include "simple_test.h"

#include <filesystem>
#include <fstream>
#include <string>

using namespace retricky::launcher;

namespace {

const std::filesystem::path kWork =
    std::filesystem::temp_directory_path() / "retricky-update-files-test";
const std::filesystem::path kFolder = kWork / "ReTricky";
const std::filesystem::path kUpdate = kFolder / "user-data" / "updates" / "unpacked";

void write(const std::filesystem::path& path, const std::string& text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path) << text;
}

std::string read(const std::filesystem::path& path) {
    std::ifstream file(path);
    std::string text;
    std::getline(file, text);
    return text;
}

// An installed ReTricky and an unpacked update, both new for every test.
void prepare() {
    std::filesystem::remove_all(kWork);
    write(kFolder / kLauncherProgram, "old launcher");
    write(kFolder / "game", "old game");
    write(kFolder / "launcher" / "links.txt", "old links");
    write(kFolder / "game-code.dll", "built on this PC");
    write(kFolder / "game-data" / "default.xbe", "the player's disc");
    write(kFolder / "user-data" / "game.toml", "the player's settings");

    write(kUpdate / kLauncherProgram, "new launcher");
    write(kUpdate / "game", "new game");
    write(kUpdate / "launcher" / "links.txt", "new links");
    write(kUpdate / "launcher" / "extra" / "more.txt", "new file");
}

} // namespace

void replacesTheFiles() {
    prepare();
    CHECK(!wasJustUpdated(kFolder));
    CHECK_EQUAL(putUpdateInPlace(kUpdate, kFolder), "");
    CHECK_EQUAL(read(kFolder / kLauncherProgram), "new launcher");
    CHECK_EQUAL(read(kFolder / "game"), "new game");
    CHECK_EQUAL(read(kFolder / "launcher" / "links.txt"), "new links");
    CHECK_EQUAL(read(kFolder / "launcher" / "extra" / "more.txt"), "new file");
    CHECK_EQUAL(read(kFolder / "game-code.dll"), "built on this PC");

    CHECK(wasJustUpdated(kFolder));
    CHECK(removeReplacedFiles(kFolder));
    CHECK(!wasJustUpdated(kFolder));
    CHECK(!std::filesystem::exists(kFolder / "game.before-update"));
    CHECK_EQUAL(read(kFolder / "game"), "new game");
}

void leavesThePlayersFilesAlone() {
    prepare();
    write(kUpdate / "user-data" / "game.toml", "not the player's");
    write(kUpdate / "game-data" / "default.xbe", "not the player's");
    write(kUpdate / "mods" / "ui" / "title" / "titlescreen.png", "not the player's");
    write(kFolder / "mods" / "ui" / "title" / "titlescreen.png", "the player's picture");
    write(kFolder / "user-data" / "saves" / "mine.before-update", "the player's own");
    CHECK_EQUAL(putUpdateInPlace(kUpdate, kFolder), "");
    CHECK(removeReplacedFiles(kFolder));
    CHECK_EQUAL(read(kFolder / "user-data" / "game.toml"), "the player's settings");
    CHECK_EQUAL(read(kFolder / "game-data" / "default.xbe"), "the player's disc");
    CHECK_EQUAL(read(kFolder / "mods" / "ui" / "title" / "titlescreen.png"),
                "the player's picture");
    CHECK_EQUAL(read(kFolder / "user-data" / "saves" / "mine.before-update"), "the player's own");
}

// They are in the mods folder, but come with ReTricky.
void replacesReTrickysLettersOnly() {
    prepare();
    const std::filesystem::path letters = std::filesystem::path("mods") / "ui" / "letters";
    write(kUpdate / letters / "ReTricky" / "large.png", "new letters");
    write(kUpdate / letters / "Mine" / "large.png", "not the player's");
    write(kFolder / letters / "ReTricky" / "large.png", "old letters");
    write(kFolder / letters / "Mine" / "large.png", "the player's letters");
    write(kFolder / letters / "Mine" / "small.before-update", "the player's own");
    CHECK_EQUAL(putUpdateInPlace(kUpdate, kFolder), "");
    CHECK(removeReplacedFiles(kFolder));
    CHECK_EQUAL(read(kFolder / letters / "ReTricky" / "large.png"), "new letters");
    CHECK(!std::filesystem::exists(kFolder / letters / "ReTricky" / "large.png.before-update"));
    CHECK_EQUAL(read(kFolder / letters / "Mine" / "large.png"), "the player's letters");
    CHECK_EQUAL(read(kFolder / letters / "Mine" / "small.before-update"), "the player's own");
}

void putsEverythingBackAfterAProblem() {
    prepare();
    // A folder with something in it, where the launcher's old file has to go. The
    // launcher is last, so everything else has been replaced by then.
    write(kFolder / (std::string(kLauncherProgram) + ".before-update") / "in-the-way", "x");
    CHECK(putUpdateInPlace(kUpdate, kFolder) != "");
    CHECK_EQUAL(read(kFolder / kLauncherProgram), "old launcher");
    CHECK_EQUAL(read(kFolder / "game"), "old game");
    CHECK_EQUAL(read(kFolder / "launcher" / "links.txt"), "old links");
    CHECK(!std::filesystem::exists(kFolder / "launcher" / "extra" / "more.txt"));
}

void refusesAnUpdateWithoutLauncher() {
    prepare();
    std::filesystem::remove(kUpdate / kLauncherProgram);
    CHECK(putUpdateInPlace(kUpdate, kFolder) != "");
    CHECK_EQUAL(read(kFolder / "game"), "old game");
}

int main() {
    RUN_TEST(replacesTheFiles);
    RUN_TEST(leavesThePlayersFilesAlone);
    RUN_TEST(replacesReTrickysLettersOnly);
    RUN_TEST(putsEverythingBackAfterAProblem);
    RUN_TEST(refusesAnUpdateWithoutLauncher);
    std::filesystem::remove_all(kWork);
    return simple_test::finish();
}
