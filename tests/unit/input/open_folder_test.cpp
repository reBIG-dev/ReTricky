#include "retricky/input/open_folder.h"

#include "simple_test.h"

#include <string>

using retricky::input::fileAddress;

void spacesAndSignsAreWrittenAsCodes() {
    CHECK_EQUAL(fileAddress("/games/SSX Tricky (ReTricky)/logs"),
                std::string("file:///games/SSX%20Tricky%20(ReTricky)/logs"));
    CHECK_EQUAL(fileAddress("/games/100% #1"), std::string("file:///games/100%25%20%231"));
}

void aDriveGetsASlashInFront() {
    CHECK_EQUAL(fileAddress("G:/games/logs"), std::string("file:///G:/games/logs"));
}

int main() {
    RUN_TEST(spacesAndSignsAreWrittenAsCodes);
    RUN_TEST(aDriveGetsASlashInFront);
    return simple_test::finish();
}
