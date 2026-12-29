// What Discord shows below a player's name.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace retricky::discord {

// Others see it below the activity, but not the player themselves.
struct Button {
    std::string label; // At most 32 characters.
    std::string address;

    bool operator==(const Button&) const = default;
};

struct Activity {
    std::string name;    // In place of the application's own. Empty: the application's.
    std::string details; // The first line. Empty: left out, like the others.
    std::string state;   // The second line.

    std::string picture;     // Its web address (https), or its name on the application's page.
    std::string pictureText; // Shown with the mouse on the picture.

    std::string smallPicture; // In the corner of the picture.
    std::string smallPictureText;

    std::vector<Button> buttons; // At most two.

    // The list of members shows the first line, and not the application's name.
    bool detailsInMemberList = false;

    // When it began, in seconds since 1970, for the time that Discord counts. 0: no time.
    std::int64_t start = 0;

    bool operator==(const Activity&) const = default;
};

} // namespace retricky::discord
