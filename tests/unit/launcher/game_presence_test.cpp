#include "game_presence.h"

#include "simple_test.h"

#include <string>

using retricky::launcher::activityFor;

void aRaceShowsWhatWhereAndWho() {
    const auto activity =
        activityFor({"Showoff, Garibaldi", "Moby, 1,200 points", "Single Player"}, 1700);
    CHECK_EQUAL(activity.name, std::string("ReTricky (Single Player)"));
    CHECK_EQUAL(activity.details, std::string("Showoff, Garibaldi"));
    CHECK_EQUAL(activity.state, std::string("Moby, 1,200 points"));
    CHECK_EQUAL(activity.start, 1700);
}

void withoutARiderThereIsOneLine() {
    const auto activity = activityFor({"In the menus", ""}, 0);
    CHECK_EQUAL(activity.details, std::string("In the menus"));
    CHECK(activity.name.empty()); // Then Discord shows the application's.
    CHECK(activity.state.empty());
}

void aRaceShowsTheRiderAndTheCourse() {
    const auto activity = activityFor({"Race, Aloha Ice Jam", "JP", "", "Aloha Ice Jam", "JP"}, 0);
    CHECK_EQUAL(activity.picture, std::string("rider_jp"));
    CHECK_EQUAL(activity.pictureText, std::string("JP"));
    CHECK_EQUAL(activity.smallPicture, std::string("track_aloha_ice_jam"));
    CHECK_EQUAL(activity.smallPictureText, std::string("Aloha Ice Jam"));
}

void whatHasNoPictureGetsNone() {
    const auto activity =
        activityFor({"Race, My Own Map", "Nobody", "", "My Own Map", "Nobody"}, 0);
    CHECK(activity.picture.ends_with("retricky-icon.png"));
    CHECK_EQUAL(activity.pictureText, std::string("ReTricky"));
    CHECK(activity.smallPicture.empty());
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
    RUN_TEST(aRaceShowsTheRiderAndTheCourse);
    RUN_TEST(whatHasNoPictureGetsNone);
    RUN_TEST(theMemberListShowsRacesOnly);
    RUN_TEST(thereAreTwoButtons);
    return simple_test::finish();
}
