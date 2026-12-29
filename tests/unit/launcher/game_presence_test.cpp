#include "game_presence.h"

#include "simple_test.h"

#include <string>

using retricky::launcher::activityFor;

void aRaceShowsWhatWhereAndWho() {
    const auto activity = activityFor({"Showoff, Garibaldi", "Moby (Single Player)"}, 1700);
    CHECK_EQUAL(activity.details, std::string("Showoff, Garibaldi"));
    CHECK_EQUAL(activity.state, std::string("Moby (Single Player)"));
    CHECK_EQUAL(activity.start, 1700);
}

void withoutARiderThereIsOneLine() {
    const auto activity = activityFor({"In the menus", ""}, 0);
    CHECK_EQUAL(activity.details, std::string("In the menus"));
    CHECK(activity.state.empty());
}

void theMemberListShowsRacesOnly() {
    CHECK(activityFor({"Race, Garibaldi", "Moby"}, 0).detailsInMemberList);
    CHECK(!activityFor({"In the menus", ""}, 0).detailsInMemberList);
}

void thereAreTwoButtons() {
    const auto buttons = activityFor({"In the menus", ""}, 0).buttons;
    CHECK_EQUAL(buttons.size(), 2u);
    for (const auto& button : buttons) {
        CHECK(button.label.size() <= 32); // Discord refuses longer ones.
        CHECK(button.address.starts_with("https://"));
    }
}

int main() {
    RUN_TEST(aRaceShowsWhatWhereAndWho);
    RUN_TEST(withoutARiderThereIsOneLine);
    RUN_TEST(theMemberListShowsRacesOnly);
    RUN_TEST(thereAreTwoButtons);
    return simple_test::finish();
}
