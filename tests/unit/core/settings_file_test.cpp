#include "retricky/core/settings_file.h"

#include "simple_test.h"

#include <string>

using retricky::core::SettingsFile;

void readsSectionsAndValues() {
    const SettingsFile file = SettingsFile::fromText("# A comment\n"
                                                     "top = 1\n"
                                                     "[display]\n"
                                                     "aspect = \"32:9\"  # the screen\n"
                                                     "sun_glare = false\n"
                                                     "\n"
                                                     "[game]\r\n"
                                                     "speed = -2.5 # a number\r\n");
    CHECK(file.problems().empty());
    CHECK_EQUAL(file.number("top").value_or(0), 1.0);
    CHECK_EQUAL(file.text("display.aspect").value_or(""), std::string("32:9"));
    CHECK_EQUAL(file.yesOrNo("display.sun_glare").value_or(true), false);
    CHECK_EQUAL(file.number("game.speed").value_or(0), -2.5);
    CHECK_EQUAL(file.names().size(), std::size_t{4});
}

void missingValuesAreEmpty() {
    const SettingsFile file = SettingsFile::fromText("[display]\naspect = \"4:3\"\n");
    CHECK(!file.text("display.hud_aspect").has_value());
    CHECK(!file.yesOrNo("aspect").has_value());
    CHECK(file.problems().empty());
}

void wrongKindsAreProblems() {
    const SettingsFile file = SettingsFile::fromText("[display]\n"
                                                     "sun_glare = \"yes\"\n"
                                                     "brightness = bright\n");
    CHECK(!file.yesOrNo("display.sun_glare").has_value());
    CHECK(!file.number("display.brightness").has_value());
    CHECK_EQUAL(file.problems().size(), std::size_t{2});
}

void badLinesAreProblemsAndTheRestIsRead() {
    const SettingsFile file = SettingsFile::fromText("[display\n"
                                                     "just words\n"
                                                     "aspect = \"16:9\n"
                                                     "[game]\n"
                                                     "unlock = true\n"
                                                     "unlock = false\n");
    CHECK_EQUAL(file.problems().size(), std::size_t{4});
    CHECK_EQUAL(file.yesOrNo("game.unlock").value_or(true), false);
}

int main() {
    RUN_TEST(readsSectionsAndValues);
    RUN_TEST(missingValuesAreEmpty);
    RUN_TEST(wrongKindsAreProblems);
    RUN_TEST(badLinesAreProblemsAndTheRestIsRead);
    return simple_test::finish();
}
