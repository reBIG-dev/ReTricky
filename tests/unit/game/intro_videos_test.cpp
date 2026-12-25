#include "intro_videos.h"

#include "retricky/core/guest_memory.h"
#include "retricky/kernel/kernel.h"

#include "simple_test.h"

#include <cstdint>

using retricky::core::GuestMemory;

namespace {
GuestMemory* gameMemory = nullptr;
constexpr std::uint32_t kReason = 0x001DF3F4;
constexpr std::uint32_t kJustStarted = 1;
constexpr std::uint32_t kCameBack = 2;

std::uint32_t reasonAfter(std::uint32_t reason) {
    gameMemory->write32(kReason, reason);
    retricky_before_first_screen();
    return gameMemory->read32(kReason);
}
} // namespace

GuestMemory* retricky::kernel::installedMemory() {
    return gameMemory;
}

void theVideosPlayUnlessSkipped() {
    intro_videos::setSkipped(false);
    CHECK_EQUAL(reasonAfter(kJustStarted), kJustStarted);
    intro_videos::setSkipped(true);
    CHECK_EQUAL(reasonAfter(kJustStarted), kCameBack);
}

void otherReasonsStay() {
    intro_videos::setSkipped(true);
    CHECK_EQUAL(reasonAfter(kCameBack), kCameBack);
    CHECK_EQUAL(reasonAfter(4u), 4u);
}

int main() {
    GuestMemory memory;
    gameMemory = &memory;
    memory.commit(0x001DF000, 0x1000);
    RUN_TEST(theVideosPlayUnlessSkipped);
    RUN_TEST(otherReasonsStay);
    return simple_test::finish();
}
