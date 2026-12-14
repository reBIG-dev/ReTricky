#include "retricky/iso/disc_image.h"
#include "retricky/iso/extract.h"
#include "retricky/iso/known_discs.h"

#include "simple_test.h"
#include "test_disc_builder.h"

#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using namespace retricky::iso;

namespace {

// A small made-up disc: two files in the root and one in a subdirectory.
test_disc::Directory sampleDisc() {
    test_disc::Directory root;
    root.files = {{"default.xbe", "not a real executable"}, {"readme.txt", "hello"}};
    test_disc::Directory data;
    data.name = "data";
    data.files = {{"track.bin", std::string(5000, 'x')}};
    root.subdirectories = {data};
    return root;
}

fs::path testFolder(const std::string& name) {
    const fs::path folder = fs::temp_directory_path() / "retricky-tests" / name;
    fs::remove_all(folder);
    fs::create_directories(folder);
    return folder;
}

fs::path writeSampleImage(const fs::path& folder, std::uint64_t partitionOffset = 0) {
    const fs::path image = folder / "disc.iso";
    CHECK(test_disc::Builder(partitionOffset).write(sampleDisc(), image));
    return image;
}

std::string readTextFile(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), {});
}

} // namespace

void listsEveryFileAndDirectory() {
    DiscImage disc(writeSampleImage(testFolder("list")));
    CHECK_EQUAL(disc.partitionOffset(), std::uint64_t(0));
    CHECK_EQUAL(disc.files().size(), std::size_t(4));
    CHECK(disc.find("default.xbe") != nullptr);
    CHECK(disc.find("data") != nullptr && disc.find("data")->isDirectory);
    CHECK(disc.find("data/track.bin") != nullptr);
    CHECK_EQUAL(disc.find("data/track.bin")->size, std::uint32_t(5000));
}

void findIgnoresLetterCase() {
    DiscImage disc(writeSampleImage(testFolder("case")));
    CHECK(disc.find("DEFAULT.XBE") != nullptr);
    CHECK(disc.find("Data/Track.BIN") != nullptr);
    CHECK(disc.find("missing.txt") == nullptr);
}

void readsFileContents() {
    DiscImage disc(writeSampleImage(testFolder("read")));
    const std::vector<char> contents = disc.readWholeFile(*disc.find("readme.txt"));
    CHECK_EQUAL(std::string(contents.begin(), contents.end()), std::string("hello"));
}

void findsPartitionInsideRedumpStyleImage() {
    const std::uint64_t xgd3Offset =
        0x02080000; // The smallest Redump offset, to keep the test fast
    DiscImage disc(writeSampleImage(testFolder("redump"), xgd3Offset));
    CHECK_EQUAL(disc.partitionOffset(), xgd3Offset);
    CHECK(disc.find("data/track.bin") != nullptr);
}

void rejectsFileThatIsNotADiscImage() {
    const fs::path folder = testFolder("not-a-disc");
    std::ofstream(folder / "random.iso", std::ios::binary) << std::string(200000, 'z');
    bool threw = false;
    try {
        DiscImage disc(folder / "random.iso");
    } catch (const DiscError&) {
        threw = true;
    }
    CHECK(threw);
}

void rejectsMissingFile() {
    bool threw = false;
    try {
        DiscImage disc(testFolder("missing") / "does-not-exist.iso");
    } catch (const DiscError&) {
        threw = true;
    }
    CHECK(threw);
}

void unknownDiscIsNotSupported() {
    DiscImage disc(writeSampleImage(testFolder("identify")));
    const DiscIdentity identity = identifyDisc(disc);
    CHECK(!identity.supported);
    CHECK_EQUAL(identity.xbeSha256.size(), std::size_t(64));
    CHECK(unsupportedDiscMessage(identity).find(identity.xbeSha256) != std::string::npos);
}

void extractionCopiesFilesAndWritesManifest() {
    const fs::path folder = testFolder("extract");
    DiscImage disc(writeSampleImage(folder));
    const fs::path output = folder / "game-data";

    std::uint64_t lastBytesDone = 0;
    extractAll(disc, output, [&](const ExtractProgress& p) { lastBytesDone = p.bytesDone; });

    CHECK_EQUAL(readTextFile(output / "readme.txt"), std::string("hello"));
    CHECK_EQUAL(readTextFile(output / "data" / "track.bin"), std::string(5000, 'x'));
    CHECK(fs::exists(output / kManifestFileName));
    CHECK_EQUAL(lastBytesDone, std::uint64_t(21 + 5 + 5000));
    CHECK(verifyExtracted(output).empty());
}

void verifyFindsChangedAndMissingFiles() {
    const fs::path folder = testFolder("verify");
    DiscImage disc(writeSampleImage(folder));
    const fs::path output = folder / "game-data";
    extractAll(disc, output);

    std::ofstream(output / "readme.txt", std::ios::binary) << "changed";
    fs::remove(output / "data" / "track.bin");

    const std::vector<VerifyProblem> problems = verifyExtracted(output);
    CHECK_EQUAL(problems.size(), std::size_t(2));
    bool sawChanged = false;
    bool sawMissing = false;
    for (const VerifyProblem& problem : problems) {
        sawChanged = sawChanged || (problem.path == "readme.txt" && problem.reason == "changed");
        sawMissing =
            sawMissing || (problem.path == "data/track.bin" && problem.reason == "missing");
    }
    CHECK(sawChanged);
    CHECK(sawMissing);
}

int main() {
    RUN_TEST(listsEveryFileAndDirectory);
    RUN_TEST(findIgnoresLetterCase);
    RUN_TEST(readsFileContents);
    RUN_TEST(findsPartitionInsideRedumpStyleImage);
    RUN_TEST(rejectsFileThatIsNotADiscImage);
    RUN_TEST(rejectsMissingFile);
    RUN_TEST(unknownDiscIsNotSupported);
    RUN_TEST(extractionCopiesFilesAndWritesManifest);
    RUN_TEST(verifyFindsChangedAndMissingFiles);
    return simple_test::finish();
}
