#include "retricky/ipc/now_playing.h"

#include "simple_test.h"

#include <filesystem>
#include <fstream>

using retricky::ipc::NowPlaying;

namespace {
const std::filesystem::path kFolder =
    std::filesystem::temp_directory_path() / "retricky-now-playing-test";
const std::filesystem::path kFile = retricky::ipc::nowPlayingPath(kFolder / "user-data");
const NowPlaying kMenus{"In the menus", ""};
} // namespace

void whatIsWrittenReadsBackTheSame() {
    const NowPlaying race{"Showoff, Tokyo Megaplex", "Moby, 1,200 points", "Single Player",
                          "Tokyo Megaplex", "Moby"};
    CHECK(retricky::ipc::writeNowPlaying(race, kFile));
    CHECK(retricky::ipc::readNowPlaying(kFile) == race);
}

void aChangeReplacesWhatWasThere() {
    CHECK(retricky::ipc::writeNowPlaying({"Race, Garibaldi", "Zoe"}, kFile));
    CHECK(retricky::ipc::writeNowPlaying(kMenus, kFile));
    CHECK(retricky::ipc::readNowPlaying(kFile) == kMenus);
}

void withoutTheFileThereIsNothing() {
    CHECK(retricky::ipc::writeNowPlaying({}, kFile));
    retricky::ipc::removeNowPlaying(kFile);
    CHECK(!retricky::ipc::readNowPlaying(kFile));
    retricky::ipc::removeNowPlaying(kFile); // Not there: nothing to do.
}

void aFolderThatCannotBeMadeIsNoDisaster() {
    std::ofstream(kFolder / "a file") << "not a folder";
    CHECK(!retricky::ipc::writeNowPlaying({}, kFolder / "a file" / "now-playing.toml"));
}

int main() {
    std::filesystem::remove_all(kFolder);
    RUN_TEST(whatIsWrittenReadsBackTheSame);
    RUN_TEST(aChangeReplacesWhatWasThere);
    RUN_TEST(withoutTheFileThereIsNothing);
    RUN_TEST(aFolderThatCannotBeMadeIsNoDisaster);
    std::filesystem::remove_all(kFolder);
    return simple_test::finish();
}
