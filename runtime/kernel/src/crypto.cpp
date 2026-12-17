// Kernel hashing functions (XcSHAInit, XcSHAUpdate, XcSHAFinal).
//
// Games use these to sign their saved games. The hash in progress lives in a
// context the game owns (116 bytes on a real console), so it is kept there
// between calls. ReTricky lays it out as:
//
//     +0   five 32-bit words of the hash
//     +20  64-bit count of bytes added so far
//     +28  64 bytes not yet hashed

#include "kernel_context.h"
#include "kernel_functions.h"

#include "retricky/core/sha1.h"

#include <cstddef>
#include <span>

namespace retricky::kernel {

namespace {

using core::Sha1;

constexpr std::uint32_t kWordsOffset = 0;
constexpr std::uint32_t kTotalBytesOffset = 20;
constexpr std::uint32_t kBufferOffset = 28;

Sha1::State loadState(std::uint32_t context) {
    Sha1::State state;
    for (std::uint32_t i = 0; i < 5; ++i) {
        state.words[i] = memory().read32(context + kWordsOffset + i * 4);
    }
    const std::uint64_t low = memory().read32(context + kTotalBytesOffset);
    const std::uint64_t high = memory().read32(context + kTotalBytesOffset + 4);
    state.totalBytes = (high << 32) | low;
    memory().readBytes(context + kBufferOffset, std::as_writable_bytes(std::span(state.buffer)));
    return state;
}

void storeState(std::uint32_t context, const Sha1::State& state) {
    for (std::uint32_t i = 0; i < 5; ++i) {
        memory().write32(context + kWordsOffset + i * 4, state.words[i]);
    }
    memory().write32(context + kTotalBytesOffset, static_cast<std::uint32_t>(state.totalBytes));
    memory().write32(context + kTotalBytesOffset + 4,
                     static_cast<std::uint32_t>(state.totalBytes >> 32));
    memory().writeBytes(context + kBufferOffset, std::as_bytes(std::span(state.buffer)));
}

} // namespace

std::uint64_t XcSHAInit(KernelCall& call) {
    storeState(call.argument(0), Sha1().state());
    return 0;
}

std::uint64_t XcSHAUpdate(KernelCall& call) {
    const std::uint32_t context = call.argument(0);
    const std::uint32_t data = call.argument(1);
    const std::uint32_t length = call.argument(2);

    Sha1 hasher(loadState(context));
    if (length > 0) {
        if (!memory().isRangeCommitted(data, length)) {
            // Let the checked read report the bad address.
            memory().read8(data);
        }
        hasher.update(memory().hostPointer(data), length);
    }
    storeState(context, hasher.state());
    return 0;
}

std::uint64_t XcSHAFinal(KernelCall& call) {
    const std::uint32_t context = call.argument(0);
    const std::uint32_t digestAddress = call.argument(1);

    Sha1 hasher(loadState(context));
    const Sha1::Digest digest = hasher.finish();
    memory().writeBytes(digestAddress, std::as_bytes(std::span(digest)));
    return 0;
}

} // namespace retricky::kernel
