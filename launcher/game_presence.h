// Shows on Discord that the launcher is open, and while the game runs what the player is
// doing in it. The game says what that is (see ipc/include/retricky/ipc/now_playing.h).
// Both only if the player wants it shown.
#pragma once

#include "retricky/discord/activity.h"
#include "retricky/discord/presence.h"
#include "retricky/ipc/now_playing.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>

namespace retricky::launcher {

// What Discord shows for it. start: when it began, in seconds since 1970.
discord::Activity activityFor(const ipc::NowPlaying& playing, std::int64_t start);

class GamePresence {
  public:
    explicit GamePresence(const std::filesystem::path& userData);

    // Call often, and right after the game started. It looks at the files once a second.
    void update(bool gameRunning);

  private:
    std::filesystem::path file_; // What the game writes.
    std::filesystem::path settingsFile_;
    bool gameWasRunning_ = false;
    bool gameHasSpoken_ = false; // Since it started.
    int looksWithoutFile_ = 0;   // In a row.
    std::int64_t start_ = 0;     // Of the game, or of the launcher while no game runs.
    std::chrono::steady_clock::time_point nextLook_;
    std::optional<discord::Presence> discord_; // Nothing without an application.
};

} // namespace retricky::launcher
