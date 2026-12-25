// See intro_videos.h.

#include "intro_videos.h"

#include "game_call.h"

#include <atomic>

namespace {

// Where the game keeps why it shows its menus: 1 when it has just started, which plays
// the videos and then sets 2, and 2 when the player comes back to them.
constexpr std::uint32_t kReason = 0x001DF3F4;
constexpr std::uint32_t kJustStarted = 1;
constexpr std::uint32_t kCameBack = 2;

std::atomic<bool> skipIntro = false;

} // namespace

void intro_videos::setSkipped(bool skipped) {
    skipIntro = skipped;
}

extern "C" void retricky_before_first_screen(void) {
    auto& memory = GameCall::memory();
    if (skipIntro && memory.read32(kReason) == kJustStarted) {
        memory.write32(kReason, kCameBack);
    }
}
