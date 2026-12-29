#include "retricky/discord/messages.h"

#include "simple_test.h"

#include <optional>
#include <string>

using namespace retricky::discord;

void aMessageStartsWithItsKindAndLength() {
    CHECK_EQUAL(packed({Kind::kClose, "{}"}), std::string("\x02\0\0\0\x02\0\0\0{}", 10));
}

void messagesAreTakenOneByOne() {
    std::string received = packed({Kind::kPing, "one"}) + packed({Kind::kMessage, "two"});
    const std::string lastByte = received.substr(received.size() - 1);
    received.pop_back();

    const std::optional<Message> first = takeMessage(received);
    CHECK(first && first->kind == Kind::kPing && first->text == "one");
    CHECK(!takeMessage(received)); // Not all there yet.

    received += lastByte;
    const std::optional<Message> second = takeMessage(received);
    CHECK(second && second->kind == Kind::kMessage && second->text == "two");
    CHECK(received.empty());
}

void aMessageThatIsFarTooLongIsNoMessage() {
    std::string received("\x01\0\0\0\xFF\xFF\xFF\xFF", 8);
    CHECK(isBroken(received));
    CHECK(!takeMessage(received));
}

void helloSaysWhichApplicationItIs() {
    CHECK(hello("123").kind == Kind::kHello);
    CHECK_EQUAL(hello("123").text, std::string(R"({"v":1,"client_id":"123"})"));
}

void onlyDiscordsAnswerMeansReady() {
    CHECK(isReady({Kind::kMessage, R"({"cmd":"DISPATCH","evt":"READY","nonce":null})"}));
    CHECK(!isReady({Kind::kMessage, R"({"cmd":"SET_ACTIVITY","evt":null})"}));
    CHECK(!isReady({Kind::kClose, R"({"code":4000,"message":"Invalid Client ID"})"}));
}

void anActivityHasAllItsParts() {
    Activity activity;
    activity.name = "ReTricky (Single Player)";
    activity.details = "Showoff, Garibaldi";
    activity.state = "Moby";
    activity.picture = "https://a/b.png";
    activity.pictureText = "ReTricky";
    activity.start = 1700;
    CHECK_EQUAL(showActivity(activity, 42, 7).text,
                std::string(R"({"cmd":"SET_ACTIVITY","args":{"pid":42,"activity":{)"
                            R"-("name":"ReTricky (Single Player)",)-"
                            R"("details":"Showoff, Garibaldi","state":"Moby",)"
                            R"("timestamps":{"start":1700},)"
                            R"("assets":{"large_image":"https://a/b.png","large_text":"ReTricky"}})"
                            R"(},"nonce":"7"})"));
}

void aSmallPictureGoesWithTheBigOne() {
    Activity activity;
    activity.picture = "https://a/course.png";
    activity.smallPicture = "https://a/moby.png";
    activity.smallPictureText = "Moby";
    CHECK(showActivity(activity, 1, 1)
              .text.find(R"("assets":{"large_image":"https://a/course.png",)"
                         R"("small_image":"https://a/moby.png","small_text":"Moby"})") !=
          std::string::npos);
}

void buttonsHaveALabelAndAnAddress() {
    Activity activity;
    activity.buttons = {{"One", "https://a"}, {"Two", "https://b"}};
    CHECK(showActivity(activity, 1, 1)
              .text.find(R"("buttons":[{"label":"One","url":"https://a"},)"
                         R"({"label":"Two","url":"https://b"}])") != std::string::npos);
}

void theMemberListCanShowTheFirstLine() {
    Activity activity;
    activity.details = "Race, Garibaldi";
    CHECK(showActivity(activity, 1, 1).text.find("status_display_type") == std::string::npos);
    activity.detailsInMemberList = true;
    CHECK(showActivity(activity, 1, 1).text.find(R"("status_display_type":2)") !=
          std::string::npos);
}

void noActivityTakesItAway() {
    CHECK_EQUAL(showActivity(std::nullopt, 42, 8).text,
                std::string(R"({"cmd":"SET_ACTIVITY","args":{"pid":42},"nonce":"8"})"));
}

void textsCannotBreakTheMessage() {
    Activity activity;
    activity.details = "a \"b\" \\ \n";
    CHECK(showActivity(activity, 1, 1).text.find(R"("details":"a \"b\" \\ \u000a")") !=
          std::string::npos);
}

// Discord refuses lines that are too long or too short, and then shows nothing at all.
void linesFitWhatDiscordTakes() {
    Activity activity;
    activity.details = std::string(127, 'a') + "\xC3\xA9" + "b"; // An e with an accent.
    activity.state = "x";
    const std::string text = showActivity(activity, 1, 1).text;
    CHECK(text.find("\"details\":\"" + std::string(127, 'a') + "\"") != std::string::npos);
    CHECK(text.find("state") == std::string::npos);
}

int main() {
    RUN_TEST(aMessageStartsWithItsKindAndLength);
    RUN_TEST(messagesAreTakenOneByOne);
    RUN_TEST(aMessageThatIsFarTooLongIsNoMessage);
    RUN_TEST(helloSaysWhichApplicationItIs);
    RUN_TEST(onlyDiscordsAnswerMeansReady);
    RUN_TEST(anActivityHasAllItsParts);
    RUN_TEST(aSmallPictureGoesWithTheBigOne);
    RUN_TEST(buttonsHaveALabelAndAnAddress);
    RUN_TEST(theMemberListCanShowTheFirstLine);
    RUN_TEST(noActivityTakesItAway);
    RUN_TEST(textsCannotBreakTheMessage);
    RUN_TEST(linesFitWhatDiscordTakes);
    return simple_test::finish();
}
