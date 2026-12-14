#include "retricky/core/log.h"

#include "simple_test.h"

#include <filesystem>
#include <fstream>
#include <string>

using namespace retricky::core;

namespace {

std::string readFile(const std::filesystem::path& path) {
    std::ifstream file(path);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

} // namespace

void writesToLogFile() {
    const auto path = std::filesystem::temp_directory_path() / "retricky_log_test" / "test.log";
    CHECK(openLogFile(path));
    CHECK(logFilePath() == path);
    logInfo("test", "hello from the test");
    const std::string contents = readFile(path);
    CHECK(contents.find("[info] test: hello from the test") != std::string::npos);
}

void dropsMessagesBelowMinimumLevel() {
    setMinimumLogLevel(LogLevel::Warning);
    logInfo("test", "should be dropped");
    logWarning("test", "should be kept");
    setMinimumLogLevel(LogLevel::Info);

    bool sawDropped = false;
    bool sawKept = false;
    for (const std::string& line : recentLogLines()) {
        sawDropped = sawDropped || line.find("should be dropped") != std::string::npos;
        sawKept = sawKept || line.find("should be kept") != std::string::npos;
    }
    CHECK(!sawDropped);
    CHECK(sawKept);
}

void keepsOnlyRecentLines() {
    for (int i = 0; i < 500; ++i) {
        logInfo("test", "line " + std::to_string(i));
    }
    const auto lines = recentLogLines();
    CHECK_EQUAL(lines.size(), std::size_t(200));
    CHECK(lines.back().find("line 499") != std::string::npos);
}

void formatsHex() {
    CHECK_EQUAL(hex32(0x154218), std::string("0x00154218"));
    CHECK_EQUAL(hex32(0xFFFFFFFF), std::string("0xFFFFFFFF"));
}

int main() {
    RUN_TEST(writesToLogFile);
    RUN_TEST(dropsMessagesBelowMinimumLevel);
    RUN_TEST(keepsOnlyRecentLines);
    RUN_TEST(formatsHex);
    return simple_test::finish();
}
