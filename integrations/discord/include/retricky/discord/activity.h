// What Discord shows below a player's name.
#pragma once

#include <cstdint>
#include <string>

namespace retricky::discord {

struct Activity {
    std::string details; // The first line. Empty: left out, like the others.
    std::string state;   // The second line.

    std::string picture;     // Its web address (https).
    std::string pictureText; // Shown with the mouse on the picture.

    // When it began, in seconds since 1970, for the time that Discord counts. 0: no time.
    std::int64_t start = 0;

    bool operator==(const Activity&) const = default;
};

} // namespace retricky::discord
