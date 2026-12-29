// Runs Presence against a stand-in for Discord, on a socket where Discord would have it.

#include "retricky/discord/messages.h"
#include "retricky/discord/presence.h"

#include "simple_test.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <optional>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

using namespace retricky::discord;
using namespace std::chrono_literals;

namespace {

const std::filesystem::path kFolder =
    std::filesystem::temp_directory_path() / ("retricky-discord-" + std::to_string(getpid()));

constexpr Presence::Pace kQuick{100ms, 50ms, 5ms};
constexpr int kPatience = 3000; // Milliseconds.

class StandIn {
  public:
    StandIn() : listener_(socket(AF_UNIX, SOCK_STREAM, 0)) {
        const std::string path = (kFolder / "discord-ipc-0").string();
        std::filesystem::remove(path);
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
        CHECK(bind(listener_, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0);
        CHECK(listen(listener_, 1) == 0);
    }

    ~StandIn() {
        hangUp();
        close(listener_);
        std::filesystem::remove(kFolder / "discord-ipc-0");
    }

    // Whether a program calls.
    bool answer() {
        if (!isWaiting(listener_, kPatience)) {
            return false;
        }
        line_ = accept(listener_, nullptr, nullptr);
        received_.clear();
        return line_ >= 0;
    }

    void hangUp() {
        if (line_ >= 0) {
            close(line_);
            line_ = -1;
        }
    }

    void say(const Message& message) {
        const std::string bytes = packed(message);
        CHECK(send(line_, bytes.data(), bytes.size(), 0) == static_cast<ssize_t>(bytes.size()));
    }

    // The next message, or nothing if none comes in time or the line was closed.
    std::optional<Message> hear(int patience = kPatience) {
        for (;;) {
            if (std::optional<Message> message = takeMessage(received_)) {
                return message;
            }
            char part[1024];
            const ssize_t count =
                isWaiting(line_, patience) ? recv(line_, part, sizeof(part), 0) : 0;
            if (count <= 0) {
                return std::nullopt;
            }
            received_.append(part, static_cast<std::size_t>(count));
        }
    }

    // Answers the call and the hello.
    void welcome() {
        CHECK(answer());
        const std::optional<Message> first = hear();
        CHECK(first && first->kind == Kind::kHello);
        say({Kind::kMessage, R"({"cmd":"DISPATCH","evt":"READY"})"});
    }

  private:
    static bool isWaiting(int line, int patience) {
        pollfd waiting{line, POLLIN, 0};
        return poll(&waiting, 1, patience) > 0;
    }

    int listener_;
    int line_ = -1;
    std::string received_;
};

Activity named(const std::string& details) {
    Activity activity;
    activity.details = details;
    return activity;
}

bool says(const std::optional<Message>& message, const std::string& text) {
    return message && message->text.find(text) != std::string::npos;
}

} // namespace

void nothingIsShownBeforeDiscordIsReady() {
    StandIn discord;
    Presence presence("123", kQuick);
    presence.show(named("In the menus"));
    CHECK(discord.answer());
    CHECK(says(discord.hear(), "\"client_id\":\"123\""));
    CHECK(!discord.hear(100));
    discord.say({Kind::kMessage, R"({"cmd":"DISPATCH","evt":"READY"})"});
    CHECK(says(discord.hear(), "In the menus"));
}

void changesAreSentAndTheLastOneWins() {
    StandIn discord;
    Presence presence("123", kQuick);
    presence.show(named("first"));
    discord.welcome();
    CHECK(says(discord.hear(), "first"));

    presence.show(named("second"));
    presence.show(named("third")); // Too soon after the first: only this one counts.
    CHECK(says(discord.hear(), "third"));

    presence.show(std::nullopt);
    const std::optional<Message> last = discord.hear();
    CHECK(last && last->text.find("\"activity\"") == std::string::npos);
}

void aPingIsAnswered() {
    StandIn discord;
    Presence presence("123", kQuick);
    presence.show(named("first"));
    discord.welcome();
    CHECK(says(discord.hear(), "first"));
    discord.say({Kind::kPing, "are you there"});
    const std::optional<Message> pong = discord.hear();
    CHECK(pong && pong->kind == Kind::kPong && pong->text == "are you there");
}

void discordCanStartLaterAndCloseInBetween() {
    Presence presence("123", kQuick);
    presence.show(named("first"));
    std::this_thread::sleep_for(100ms);

    StandIn discord;
    discord.welcome();
    CHECK(says(discord.hear(), "first"));

    discord.hangUp();
    discord.welcome();
    CHECK(says(discord.hear(), "first"));
}

void discordIsLeftAloneWithNothingToShow() {
    StandIn discord;
    auto presence = std::make_unique<Presence>("123", kQuick);
    presence->show(std::nullopt);
    std::this_thread::sleep_for(100ms);
    presence.reset();

    // Only now does a program call: the one above did not.
    Presence other("456", kQuick);
    other.show(named("first"));
    CHECK(discord.answer());
    CHECK(says(discord.hear(), "456"));
}

int main() {
    std::filesystem::create_directories(kFolder);
    setenv("XDG_RUNTIME_DIR", kFolder.c_str(), 1);
    RUN_TEST(nothingIsShownBeforeDiscordIsReady);
    RUN_TEST(changesAreSentAndTheLastOneWins);
    RUN_TEST(aPingIsAnswered);
    RUN_TEST(discordCanStartLaterAndCloseInBetween);
    RUN_TEST(discordIsLeftAloneWithNothingToShow);
    std::filesystem::remove_all(kFolder);
    return simple_test::finish();
}
