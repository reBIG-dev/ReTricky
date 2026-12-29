// Shows on Discord what the player is doing in the game, while the launcher waits for the
// game to end. The game says what that is, and only if the player wants it shown (see
// ipc/include/retricky/ipc/now_playing.h).
#pragma once

#include "retricky/discord/activity.h"
#include "retricky/discord/presence.h"
#include "retricky/ipc/now_playing.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>

namespace retricky::launcher {

// What Discord shows for it. start: when the game started, in seconds since 1970.
discord::Activity activityFor(const ipc::NowPlaying& playing, std::int64_t start);

class GamePresence {
  public:
    explicit GamePresence(const std::filesystem::path& userData);

    // Call often, and right after the game started. It looks at the game's file once a
    // second.
    void update(bool gameRunning);

  private:
    std::filesystem::path file_;
    bool gameWasRunning_ = false;
    std::int64_t start_ = 0; // Of the game that is running.
    std::chrono::steady_clock::time_point nextLook_;
    std::optional<discord::Presence> discord_; // Nothing without an application.
};

} // namespace retricky::launcher
