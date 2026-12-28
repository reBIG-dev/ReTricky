#include "retricky/input/program_folders.h"

#include "simple_test.h"

#include <filesystem>

using namespace retricky::input;

namespace {

void findsTheAppAroundItsFiles() {
    const std::filesystem::path app = "/Applications/ReTricky.app";
    CHECK(appAround("/Applications/ReTricky.app/Contents/Resources/") == app);
    CHECK(appAround("/Applications/ReTricky.app/Contents/Resources") == app);
}

void otherFoldersAreNoApp() {
    CHECK(appAround("/home/player/ReTricky/").empty());
    CHECK(appAround("/home/player/Contents/Resources/").empty());
    CHECK(appAround("/Applications/ReTricky.app/").empty());
    CHECK(appAround("").empty());
}

// This test is not in an app, so all is in the folder it is in.
void withoutAnAppEverythingIsTogether() {
    CHECK(std::filesystem::is_directory(programFolder()));
    CHECK(playerFolder() == programFolder());
    CHECK(programFile("retricky").parent_path() == programFolder().parent_path());
}

} // namespace

int main() {
    RUN_TEST(findsTheAppAroundItsFiles);
    RUN_TEST(otherFoldersAreNoApp);
    RUN_TEST(withoutAnAppEverythingIsTogether);
    return simple_test::finish();
}
