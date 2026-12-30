#include "hub_account.h"

#include "simple_test.h"

using namespace retricky::launcher;

static void readsThePlayer() {
    const HubPlayer player = playerFromAnswer(
        R"({"user":{"username":"SlawPro","avatarUrl":)"
        R"("https://trickyhub.rebig-info.workers.dev/api/files/a.jpg","isAdmin":true}})");
    CHECK_EQUAL(player.name, "SlawPro");
    CHECK_EQUAL(player.pictureAddress, "https://trickyhub.rebig-info.workers.dev/api/files/a.jpg");
    CHECK(player.admin);
}

static void takesPicturesFromTrickyHubOnly() {
    const HubPlayer player = playerFromAnswer(
        R"({"user":{"username":"A","avatarUrl":"https://example.com/a.jpg","isAdmin":false}})");
    CHECK_EQUAL(player.pictureAddress, "");
    CHECK(!player.admin);
}

static void isNobodyWithoutAnAnswer() {
    CHECK_EQUAL(playerFromAnswer("").name, "");
    CHECK_EQUAL(playerFromAnswer(R"({"error":"Not signed in."})").name, "");
}

static void knowsCodes() {
    CHECK(isSignInCode("K7RM-4XPD"));
    CHECK(!isSignInCode(""));
    CHECK(!isSignInCode("K7RM4XPD9"));
    CHECK(!isSignInCode("K7RM-4X&D"));
}

int main() {
    RUN_TEST(readsThePlayer);
    RUN_TEST(takesPicturesFromTrickyHubOnly);
    RUN_TEST(isNobodyWithoutAnAnswer);
    RUN_TEST(knowsCodes);
    return simple_test::finish();
}
