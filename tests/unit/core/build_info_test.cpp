#include "retricky/core/build_info.h"
#include "retricky/core/version.h"

#include "simple_test.h"

#include <string>

using namespace retricky::core;

void versionMatchesTheGeneratedHeader() {
    const Version current = version();
    CHECK_EQUAL(current.major, RETRICKY_VERSION_MAJOR);
    CHECK_EQUAL(current.minor, RETRICKY_VERSION_MINOR);
    CHECK_EQUAL(current.patch, RETRICKY_VERSION_PATCH);
}

void versionStringMatchesTheNumbers() {
    const Version current = version();
    const std::string expected = std::to_string(current.major) + "." +
                                 std::to_string(current.minor) + "." +
                                 std::to_string(current.patch);
    CHECK_EQUAL(std::string(versionString()), expected);
}

void platformIsOneWeSupport() {
    const std::string platform(platformName());
    CHECK(platform == "Windows" || platform == "Linux" || platform == "macOS");
}

void architectureIsKnownOnSupportedMachines() {
    const std::string architecture(architectureName());
    CHECK(architecture == "x86_64" || architecture == "arm64");
}

void compilerIsDescribed() {
    CHECK(!compilerDescription().empty());
    CHECK(compilerDescription() != "unknown compiler");
}

void summaryContainsEveryPart() {
    const std::string text = summary();
    CHECK(text.find("ReTricky") != std::string::npos);
    CHECK(text.find(versionString()) != std::string::npos);
    CHECK(text.find(platformName()) != std::string::npos);
    CHECK(text.find(architectureName()) != std::string::npos);
}

int main() {
    RUN_TEST(versionMatchesTheGeneratedHeader);
    RUN_TEST(versionStringMatchesTheNumbers);
    RUN_TEST(platformIsOneWeSupport);
    RUN_TEST(architectureIsKnownOnSupportedMachines);
    RUN_TEST(compilerIsDescribed);
    RUN_TEST(summaryContainsEveryPart);
    return simple_test::finish();
}
