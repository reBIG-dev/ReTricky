#include "game_presence.h"

#include "retricky/settings/discord_application.h"

#include <string>

namespace retricky::launcher {

namespace {

constexpr const char* kPicture =
    "https://raw.githubusercontent.com/reBIG-dev/ReTricky/main/assets/branding/retricky-icon.png";

} // namespace

discord::Activity activityFor(const ipc::NowPlaying& playing, std::int64_t start) {
    discord::Activity activity;
    activity.details = playing.doing;
    activity.state = playing.who;
    activity.picture = kPicture;
    activity.pictureText = "ReTricky";
    activity.start = start;
    return activity;
}

GamePresence::GamePresence(const std::filesystem::path& userData)
    : file_(ipc::nowPlayingPath(userData)) {
    if (!settings::kDiscordApplicationId.empty()) {
        discord_.emplace(std::string(settings::kDiscordApplicationId));
    }
}

void GamePresence::update(bool gameRunning) {
    if (!discord_) {
        return;
    }

    if (gameRunning && !gameWasRunning_) {
        ipc::removeNowPlaying(file_); // From an earlier game: this one is still loading.
        start_ = std::chrono::duration_cast<std::chrono::seconds>(
                     std::chrono::system_clock::now().time_since_epoch())
                     .count();
    }
    gameWasRunning_ = gameRunning;

    if (!gameRunning) {
        discord_->show(std::nullopt);
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    if (now < nextLook_) {
        return;
    }
    nextLook_ = now + std::chrono::seconds(1);

    const std::optional<ipc::NowPlaying> playing = ipc::readNowPlaying(file_);
    discord_->show(playing ? std::optional(activityFor(*playing, start_)) : std::nullopt);
}

} // namespace retricky::launcher
