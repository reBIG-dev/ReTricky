// The messages between a program and Discord on the same computer.
//
// Each is a number for its kind and the length of its text, both 32 bits with the lowest
// byte first, and then the text, which is JSON.
#pragma once

#include "retricky/discord/activity.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace retricky::discord {

enum class Kind : std::uint32_t {
    kHello = 0, // Says which application this is.
    kMessage = 1,
    kClose = 2,
    kPing = 3, // To be answered with a pong with the same text.
    kPong = 4,
};

struct Message {
    Kind kind = Kind::kMessage;
    std::string text;
};

// A message as it is sent.
std::string packed(const Message& message);

// Takes the first message off what was received, or nothing if it is not all there yet.
std::optional<Message> takeMessage(std::string& received);

// Whether what is received cannot be Discord's, so there is no use in reading on.
bool isBroken(std::string_view received);

// The first message to send. applicationId: the number Discord gave the application.
Message hello(std::string_view applicationId);

// Whether this is Discord's answer that it is ready for more.
bool isReady(const Message& message);

// Shows an activity, or takes it away if there is none. process: the number of the
// program that shows it. number: a different one for each message.
Message showActivity(const std::optional<Activity>& activity, std::uint32_t process,
                     std::uint32_t number);

} // namespace retricky::discord
