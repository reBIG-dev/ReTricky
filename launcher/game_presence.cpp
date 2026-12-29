#include "game_presence.h"

#include "retricky/settings/discord_application.h"
#include "retricky/settings/game_settings.h"

#include <string>

namespace retricky::launcher {

namespace {

constexpr const char* kPicture =
    "https://raw.githubusercontent.com/reBIG-dev/ReTricky/main/assets/branding/retricky-icon.png";

std::int64_t secondsSince1970() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

} // namespace

discord::Activity activityFor(const ipc::NowPlaying& playing, std::int64_t start) {
    discord::Activity activity;
    activity.details = playing.doing;
    activity.state = playing.who;
    activity.start = start;
    activity.picture = kPicture;
    activity.pictureText = "ReTricky";

    // "In the menus" alone would not say of which game, so that shows the name.
    activity.detailsInMemberList = !playing.who.empty();

    activity.buttons = {
        {"Download ReTricky", "https://github.com/reBIG-dev/ReTricky/releases/latest"},
        {"Join our Discord", "https://discord.gg/TQJJsWuSwu"}};
    return activity;
}

GamePresence::GamePresence(const std::filesystem::path& userData)
    : file_(ipc::nowPlayingPath(userData)), settingsFile_(settings::gameSettingsPath(userData)) {
    if (!settings::kDiscordApplicationId.empty()) {
        discord_.emplace(std::string(settings::kDiscordApplicationId));
    }
}

void GamePresence::update(bool gameRunning) {
    if (!discord_) {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    if (start_ == 0 || gameRunning != gameWasRunning_) {
        gameWasRunning_ = gameRunning;
        start_ = secondsSince1970();
        nextLook_ = now;
        if (gameRunning) {
            ipc::removeNowPlaying(file_); // From an earlier game: this one is still loading.
            gameHasSpoken_ = false;
        }
    }

    if (now < nextLook_) {
        return;
    }
    nextLook_ = now + std::chrono::seconds(1);

    if (!gameRunning) {
        const bool wanted = settings::readGameSettings(settingsFile_).settings.discord;
        discord_->show(wanted ? std::optional(activityFor({"In the launcher", ""}, start_))
                              : std::nullopt);
        return;
    }

    // While the game loads, Discord goes on showing the launcher.
    const std::optional<ipc::NowPlaying> playing = ipc::readNowPlaying(file_);
    gameHasSpoken_ = gameHasSpoken_ || playing;
    if (gameHasSpoken_) {
        discord_->show(playing ? std::optional(activityFor(*playing, start_)) : std::nullopt);
    }
}

} // namespace retricky::launcher
