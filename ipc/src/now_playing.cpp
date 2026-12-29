#include "retricky/ipc/now_playing.h"

#include "retricky/core/settings_file.h"

#include <chrono>
#include <fstream>
#include <functional>
#include <system_error>
#include <thread>

namespace retricky::ipc {

namespace {

// Windows does not replace or remove a file while the other program has it open, which
// is over in no time. So this tries a few times.
bool tryAFewTimes(const std::function<void(std::error_code&)>& change) {
    constexpr int kTries = 20;
    constexpr std::chrono::milliseconds kPause(10);
    for (int i = 0; i < kTries; ++i) {
        std::error_code problem;
        change(problem);
        if (!problem) {
            return true;
        }
        std::this_thread::sleep_for(kPause);
    }
    return false;
}

} // namespace

std::filesystem::path nowPlayingPath(const std::filesystem::path& userData) {
    return userData / "now-playing.toml";
}

bool writeNowPlaying(const NowPlaying& playing, const std::filesystem::path& path) {
    std::error_code ignored; // Then the file cannot be opened either.
    std::filesystem::create_directories(path.parent_path(), ignored);

    // Written beside the old one and swapped in, so the launcher never reads half a file.
    std::filesystem::path written = path;
    written += ".new";
    {
        std::ofstream file(written, std::ios::binary | std::ios::trunc);
        file << "# What you are doing in the game, for the launcher to show on Discord.\n"
             << "[now_playing]\n"
             << "doing = \"" << playing.doing << "\"\n"
             << "who = \"" << playing.who << "\"\n"
             << "players = \"" << playing.players << "\"\n"
             << "course = \"" << playing.course << "\"\n"
             << "rider = \"" << playing.rider << "\"\n";
        file.close();
        if (!file) {
            return false;
        }
    }

    return tryAFewTimes(
        [&](std::error_code& problem) { std::filesystem::rename(written, path, problem); });
}

std::optional<NowPlaying> readNowPlaying(const std::filesystem::path& path) {
    const std::optional<core::SettingsFile> file = core::SettingsFile::read(path);
    if (!file) {
        return std::nullopt;
    }
    return NowPlaying{file->text("now_playing.doing").value_or(""),
                      file->text("now_playing.who").value_or(""),
                      file->text("now_playing.players").value_or(""),
                      file->text("now_playing.course").value_or(""),
                      file->text("now_playing.rider").value_or("")};
}

void removeNowPlaying(const std::filesystem::path& path) {
    tryAFewTimes([&](std::error_code& problem) { std::filesystem::remove(path, problem); });
}

} // namespace retricky::ipc
