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

int main() {
    RUN_TEST(aRaceShowsWhatWhereAndWho);
    RUN_TEST(withoutARiderThereIsOneLine);
    return simple_test::finish();
}
