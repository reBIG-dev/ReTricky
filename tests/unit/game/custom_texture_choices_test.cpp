#include "custom_texture_choices.h"

#include "simple_test.h"

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

using custom_texture_choices::Choices;
using custom_texture_packages::Kind;
using custom_texture_packages::Place;

namespace {

const std::filesystem::path kFolder =
    std::filesystem::temp_directory_path() / "retricky_custom_texture_choices_test";
const std::filesystem::path kFile = kFolder / "custom_texture_choices.json";

const Place kSuit = {Kind::kOutfit, 10, 1}; // Brodi's.
const Place kBoard = {Kind::kBoard, 10, 12};

void keepsChoices() {
    Choices choices(kFile);
    CHECK(choices.all().empty());
    CHECK(choices.choose(kSuit, "My \"suit\""));
    CHECK(choices.choose(kBoard, "a"));
    CHECK(choices.choose(kBoard, "b"));

    const Choices again(kFile);
    CHECK_EQUAL(again.all().size(), std::size_t{2});
    CHECK(again.all() == choices.all());
    CHECK(again.all().contains(kSuit) && again.all().at(kSuit) == "My \"suit\"");
    CHECK(again.all().contains(kBoard) && again.all().at(kBoard) == "b");
}

void backToTheGamesOwn() {
    Choices choices(kFile);
    CHECK(choices.choose(kSuit, std::nullopt));
    CHECK(!Choices(kFile).all().contains(kSuit));
}

void leavesOutWhatIsNoPlace() {
    std::ofstream(kFile) << R"({"skins": {"brodi 8": "a", "mmm 1": "a", "brodi": "a",)"
                            R"( "zoe 2": 5, "eddie 7": "right"}, "boards": 3})";
    const Choices choices(kFile);
    CHECK_EQUAL(choices.all().size(), std::size_t{1});
    CHECK(choices.all().contains({Kind::kOutfit, 0, 7}));

    std::ofstream(kFile) << "damaged";
    CHECK(Choices(kFile).all().empty());
}

} // namespace

int main() {
    std::filesystem::remove_all(kFolder);
    RUN_TEST(keepsChoices);
    RUN_TEST(backToTheGamesOwn);
    RUN_TEST(leavesOutWhatIsNoPlace);
    std::filesystem::remove_all(kFolder);
    return simple_test::finish();
}
