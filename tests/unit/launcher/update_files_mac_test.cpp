#include "update_files.h"

#include "simple_test.h"

#include <filesystem>
#include <fstream>
#include <string>

using namespace retricky::launcher;

namespace {

const std::filesystem::path kWork =
    std::filesystem::temp_directory_path() / "retricky-update-files-mac-test";
const std::filesystem::path kApp = kWork / "Applications" / "ReTricky.app";
const std::filesystem::path kUpdate = kWork / "unpacked";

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

// An installed app and an unpacked update, both new for every test.
void prepare() {
    std::filesystem::remove_all(kWork);
    write(kApp / "Contents" / "Info.plist", "old app");
    write(kApp / "Contents" / "Resources" / "old-file.txt", "only in the old app");
    write(kUpdate / "ReTricky.app" / "Contents" / "Info.plist", "new app");
}

void replacesTheWholeApp() {
    prepare();
    CHECK(!wasJustUpdated(kApp));
    CHECK_EQUAL(putUpdateInPlace(kUpdate, kApp), "");
    CHECK_EQUAL(read(kApp / "Contents" / "Info.plist"), "new app");
    CHECK(!std::filesystem::exists(kApp / "Contents" / "Resources" / "old-file.txt"));

    CHECK(wasJustUpdated(kApp));
    CHECK(removeReplacedFiles(kApp));
    CHECK(!wasJustUpdated(kApp));
    CHECK_EQUAL(read(kApp / "Contents" / "Info.plist"), "new app");
}

void keepsTheAppIfTheUpdateHasNone() {
    prepare();
    std::filesystem::remove_all(kUpdate / "ReTricky.app");
    write(kUpdate / "README.txt", "no app");
    CHECK(putUpdateInPlace(kUpdate, kApp) != "");
    CHECK_EQUAL(read(kApp / "Contents" / "Info.plist"), "old app");
    CHECK(!wasJustUpdated(kApp));
}

} // namespace

int main() {
    RUN_TEST(replacesTheWholeApp);
    RUN_TEST(keepsTheAppIfTheUpdateHasNone);
    std::filesystem::remove_all(kWork);
    return simple_test::finish();
}
