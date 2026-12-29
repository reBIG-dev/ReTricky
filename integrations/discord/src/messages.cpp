#include "retricky/discord/messages.h"

#include <cstddef>
#include <vector>

namespace retricky::discord {

namespace {

constexpr std::size_t kHeaderSize = 8;

// Far longer than any message of Discord's.
constexpr std::uint32_t kLongestText = 1024 * 1024;

// The most characters Discord takes in a line. It refuses one with fewer than two.
constexpr std::size_t kLongestLine = 128;
constexpr std::size_t kShortestLine = 2;

// What Discord calls the first line, as what the list of members shows.
constexpr int kDetails = 2;

void addNumber(std::string& bytes, std::uint32_t number) {
    for (int shift = 0; shift < 32; shift += 8) {
        bytes += static_cast<char>((number >> shift) & 0xFF);
    }
}

std::uint32_t numberAt(std::string_view bytes, std::size_t position) {
    std::uint32_t number = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        number |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[position + i]))
                  << (8 * i);
    }
    return number;
}

// A text as JSON writes it, in quotes.
std::string quoted(std::string_view text) {
    constexpr std::string_view kHexDigits = "0123456789abcdef";
    std::string json = "\"";
    for (const char character : text) {
        const auto code = static_cast<unsigned char>(character);
        if (character == '"' || character == '\\') {
            json += '\\';
            json += character;
        } else if (code < 0x20) {
            json += "\\u00";
            json += kHexDigits[code >> 4];
            json += kHexDigits[code & 0xF];
        } else {
            json += character;
        }
    }
    return json + "\"";
}

// Cut off where Discord would refuse it, but not in the middle of a letter that takes
// several bytes.
std::string_view shortened(std::string_view line) {
    if (line.size() <= kLongestLine) {
        return line;
    }
    std::size_t end = kLongestLine;
    while (end > 0 && (static_cast<unsigned char>(line[end]) & 0xC0) == 0x80) {
        --end;
    }
    return line.substr(0, end);
}

std::string object(const std::vector<std::string>& members) {
    std::string json = "{";
    for (const std::string& member : members) {
        json += (json.size() > 1 ? "," : "") + member;
    }
    return json + "}";
}

// Adds a picture and its text to the members of an activity's "assets".
void addPicture(std::vector<std::string>& members, const std::string& size,
                const std::string& address, const std::string& text) {
    if (address.empty()) {
        return;
    }
    members.push_back("\"" + size + "_image\":" + quoted(address));
    if (text.size() >= kShortestLine) {
        members.push_back("\"" + size + "_text\":" + quoted(shortened(text)));
    }
}

std::string buttonsText(const std::vector<Button>& buttons) {
    std::string json = "[";
    for (const Button& button : buttons) {
        json += (json.size() > 1 ? "," : "") +
                object({"\"label\":" + quoted(button.label), "\"url\":" + quoted(button.address)});
    }
    return json + "]";
}

std::string activityText(const Activity& activity) {
    std::vector<std::string> members;
    if (activity.name.size() >= kShortestLine) {
        members.push_back("\"name\":" + quoted(shortened(activity.name)));
    }
    if (activity.details.size() >= kShortestLine) {
        members.push_back("\"details\":" + quoted(shortened(activity.details)));
        if (activity.detailsInMemberList) {
            members.push_back("\"status_display_type\":" + std::to_string(kDetails));
        }
    }
    if (activity.state.size() >= kShortestLine) {
        members.push_back("\"state\":" + quoted(shortened(activity.state)));
    }
    if (activity.start != 0) {
        members.push_back("\"timestamps\":{\"start\":" + std::to_string(activity.start) + "}");
    }

    std::vector<std::string> pictures;
    addPicture(pictures, "large", activity.picture, activity.pictureText);
    addPicture(pictures, "small", activity.smallPicture, activity.smallPictureText);
    if (!pictures.empty()) {
        members.push_back("\"assets\":" + object(pictures));
    }
    if (!activity.buttons.empty()) {
        members.push_back("\"buttons\":" + buttonsText(activity.buttons));
    }

    return object(members);
}

} // namespace

std::string packed(const Message& message) {
    std::string bytes;
    addNumber(bytes, static_cast<std::uint32_t>(message.kind));
    addNumber(bytes, static_cast<std::uint32_t>(message.text.size()));
    return bytes + message.text;
}

std::optional<Message> takeMessage(std::string& received) {
    if (received.size() < kHeaderSize || isBroken(received)) {
        return std::nullopt;
    }
    const std::size_t length = numberAt(received, 4);
    if (received.size() - kHeaderSize < length) {
        return std::nullopt;
    }
    Message message{static_cast<Kind>(numberAt(received, 0)), received.substr(kHeaderSize, length)};
    received.erase(0, kHeaderSize + length);
    return message;
}

bool isBroken(std::string_view received) {
    return received.size() >= kHeaderSize && numberAt(received, 4) > kLongestText;
}

Message hello(std::string_view applicationId) {
    return {Kind::kHello, "{\"v\":1,\"client_id\":" + quoted(applicationId) + "}"};
}

bool isReady(const Message& message) {
    return message.kind == Kind::kMessage &&
           message.text.find("\"evt\":\"READY\"") != std::string::npos;
}

Message showActivity(const std::optional<Activity>& activity, std::uint32_t process,
                     std::uint32_t number) {
    std::vector<std::string> arguments = {"\"pid\":" + std::to_string(process)};
    if (activity) {
        arguments.push_back("\"activity\":" + activityText(*activity));
    }
    return {Kind::kMessage, object({"\"cmd\":\"SET_ACTIVITY\"", "\"args\":" + object(arguments),
                                    "\"nonce\":" + quoted(std::to_string(number))})};
}

} // namespace retricky::discord
