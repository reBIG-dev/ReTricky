#include "game_presence.h"

#include "retricky/settings/discord_application.h"
#include "retricky/settings/game_settings.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace retricky::launcher {

namespace {

constexpr const char* kIcon =
    "https://raw.githubusercontent.com/reBIG-dev/ReTricky/main/assets/branding/retricky-icon.png";

// Those with a picture on the application's page at Discord. A name without one there
// shows a question mark.
constexpr std::array<std::string_view, 12> kRiders = {"Eddie",  "Kaori",  "Luther", "Mac",
                                                      "Moby",   "Zoe",    "JP",     "Elise",
                                                      "Psymon", "Seeiah", "Brodi",  "Marisol"};
constexpr std::array<std::string_view, 10> kCourses = {
    "Garibaldi",     "Snowdream", "Elysium Alps", "Mesablanca",     "Merqury City",
    "Aloha Ice Jam", "Pipedream", "Untracked",    "Tokyo Megaplex", "Alaska"};

template <std::size_t Count>
bool isOneOf(const std::array<std::string_view, Count>& names, std::string_view name) {
    return std::ranges::find(names, name) != names.end();
}

// Such as track_aloha_ice_jam for Aloha Ice Jam.
std::string pictureName(std::string_view kind, std::string_view name) {
    std::string picture = std::string(kind) + "_";
    for (const char letter : name) {
        const bool isCapital = letter >= 'A' && letter <= 'Z';
        picture += letter == ' ' ? '_' : isCapital ? static_cast<char>(letter - 'A' + 'a') : letter;
    }
    return picture;
}

// Without the file of the game, before Discord shows nothing.
constexpr int kLooksUntilGone = 3;

std::int64_t secondsSince1970() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

} // namespace

discord::Activity activityFor(const ipc::NowPlaying& playing, std::int64_t start) {
    discord::Activity activity;
    if (!playing.players.empty()) {
        activity.name = "ReTricky (" + playing.players + ")";
    }
    activity.details = playing.doing;
    activity.state = playing.who;
    activity.start = start;

    if (isOneOf(kRiders, playing.rider)) {
        activity.picture = pictureName("rider", playing.rider);
        activity.pictureText = playing.rider;
    } else {
        activity.picture = kIcon;
        activity.pictureText = "ReTricky";
    }
    if (isOneOf(kCourses, playing.course)) {
        activity.smallPicture = pictureName("track", playing.course);
        activity.smallPictureText = playing.course;
    }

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
            looksWithoutFile_ = 0;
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
    if (playing) {
        gameHasSpoken_ = true;
        looksWithoutFile_ = 0;
        discord_->show(activityFor(*playing, start_));
        return;
    }

    // Gone because the player switched it off. A single look can also fail because the
    // game is just replacing the file.
    ++looksWithoutFile_;
    if (gameHasSpoken_ && looksWithoutFile_ >= kLooksUntilGone) {
        discord_->show(std::nullopt);
    }
}

} // namespace retricky::launcher
