// Keeps Discord showing what the player is doing.
//
// It has a thread of its own, so the launcher never waits for Discord. If Discord is not
// running it is looked for now and then, so it can also be started later.
#pragma once

#include "retricky/discord/activity.h"

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

namespace retricky::discord {

class Presence {
  public:
    struct Pace {
        // Discord takes five changes in 20 seconds, and drops what comes on top. The race
        // time changes all the time, so this stays below that.
        std::chrono::milliseconds betweenChanges{5000};
        std::chrono::milliseconds betweenSearches{15000};
        std::chrono::milliseconds betweenLooks{250}; // At what Discord sends.
    };

    // applicationId: the number Discord gave the application.
    explicit Presence(std::string applicationId) : Presence(std::move(applicationId), Pace{}) {}
    Presence(std::string applicationId, Pace pace);

    // Closes the line, and with that Discord takes the activity away.
    ~Presence();

    Presence(const Presence&) = delete;
    Presence& operator=(const Presence&) = delete;

    // Shows an activity, or none. Returns at once. Discord is only looked for once there
    // is something to show.
    void show(std::optional<Activity> activity);

  private:
    void run();

    // Waits for this long, or less if there is something new to show or it has to stop.
    // Returns false once it has to stop.
    bool wait(std::chrono::milliseconds time);

    std::string applicationId_;
    Pace pace_;

    std::mutex mutex_;
    std::condition_variable changed_;
    std::optional<Activity> wanted_;
    bool isNew_ = false; // Whether wanted_ changed since the last wait.
    bool stopping_ = false;

    std::thread thread_; // Last, so it starts when everything else is there.
};

} // namespace retricky::discord
