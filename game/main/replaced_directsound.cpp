// The game's DirectSound, supplied by ReTricky.
//
// The game was built with the Xbox version of DirectSound, which plays sound
// on the Xbox's own audio chip. A PC has no such chip, so ReTricky replaces the
// DirectSound functions the game calls and will play the sound through SDL3.
//
// The game uses DirectSound "buffers": it creates one per sound, hands it the
// sound data (SetBufferData), then starts it (Play) and stops it (Stop), and
// asks how far it has got (GetStatus, GetCurrentPosition).
//
// This first version plays nothing yet, but it keeps time: a buffer that was
// started reports that it is playing, and where it is, for as long as the real
// sound would have lasted, so the game sees sounds finish when it expects to.
//
// The game passes each buffer around as a pointer. The original functions
// subtract 0x1C from it to find their object; ReTricky's buffers are small
// blocks of game memory, used only as names for the SoundBuffer records below.

#include "game_call.h"

#include "retricky/core/log.h"

#include <chrono>
#include <cstdint>
#include <map>
#include <set>
#include <string>

namespace {

using Clock = std::chrono::steady_clock;

struct SoundBuffer {
    std::uint32_t format = 0;         // Guest address of its WAVEFORMATEX, or 0.
    std::uint32_t bytesPerSecond = 0; // From the format.
    std::uint32_t data = 0;           // Guest address of the sound data.
    std::uint32_t dataBytes = 0;
    bool playing = false;
    bool looping = false;
    Clock::time_point startedAt{};
};

std::map<std::uint32_t, SoundBuffer> buffers;

// Guest memory that gives each object an address of its own.
constexpr std::uint32_t kObjectPoolSize = 64 * 1024;
constexpr std::uint32_t kObjectSize = 0x40;
std::uint32_t objectPool = 0;
std::uint32_t nextObject = 0;
std::uint32_t directSoundObject = 0;

constexpr std::uint32_t kOk = 0;
constexpr std::uint32_t kOutOfMemory = 0x8007000E;

// Play() flag: start again from the beginning at the end.
constexpr std::uint32_t kPlayLooping = 0x00000001;
// GetStatus() result flags.
constexpr std::uint32_t kStatusPlaying = 0x00000001;
constexpr std::uint32_t kStatusLooping = 0x00000004;

std::uint32_t newObject() {
    if (objectPool == 0) {
        objectPool = retricky::kernel::allocateContiguousMemory(kObjectPoolSize);
        nextObject = objectPool;
    }
    if (objectPool == 0 || nextObject + kObjectSize > objectPool + kObjectPoolSize) {
        return 0;
    }
    const std::uint32_t object = nextObject;
    nextObject += kObjectSize;
    return object;
}

void noteNotPlayedYet(const char* name) {
    static std::set<std::string> seen;
    if (seen.insert(name).second) {
        retricky::core::logInfo("sound", std::string(name) + " called (no sound yet)");
    }
}

// Creates a buffer from a DSBUFFERDESC (size, flags, buffer bytes, format, ...).
std::uint32_t createBuffer(std::uint32_t description) {
    auto& memory = GameCall::memory();
    const std::uint32_t object = newObject();
    if (object == 0) {
        return 0;
    }
    SoundBuffer buffer;
    if (description != 0) {
        buffer.format = memory.read32(description + 0x0C);
        if (buffer.format != 0) {
            buffer.bytesPerSecond = memory.read32(buffer.format + 8);
        }
    }
    buffers[object] = buffer;
    return object;
}

// How far into its data a buffer is, in bytes. Marks a sound that has played
// to its end (and does not loop) as stopped.
std::uint32_t playPosition(SoundBuffer& buffer) {
    if (!buffer.playing || buffer.bytesPerSecond == 0 || buffer.dataBytes == 0) {
        return 0;
    }
    const auto elapsed = std::chrono::duration<double>(Clock::now() - buffer.startedAt).count();
    const auto bytes = static_cast<std::uint64_t>(elapsed * buffer.bytesPerSecond);
    if (bytes < buffer.dataBytes) {
        return static_cast<std::uint32_t>(bytes);
    }
    if (buffer.looping) {
        return static_cast<std::uint32_t>(bytes % buffer.dataBytes);
    }
    buffer.playing = false;
    return 0;
}

SoundBuffer* findBuffer(std::uint32_t object) {
    const auto found = buffers.find(object);
    return found == buffers.end() ? nullptr : &found->second;
}

// Methods that only change how a sound would be heard (volume, pitch, ...).
void acceptSetting(const char* name, std::uint32_t stackArgumentCount) {
    GameCall call;
    noteNotPlayedYet(name);
    call.finish(stackArgumentCount, kOk);
}

} // namespace

extern "C" {

// DirectSoundCreate(device, where to store the DirectSound object, unused).
void replaced_DirectSoundCreate(void) {
    GameCall call;
    if (directSoundObject == 0) {
        directSoundObject = newObject();
        retricky::core::logInfo("sound", "DirectSound created (no sound yet)");
    }
    GameCall::memory().write32(call.argument(1), directSoundObject);
    call.finish(3, kOk);
}

// IDirectSound Release(DirectSound).
void replaced_DirectSound_Release(void) {
    GameCall call;
    call.finish(1, 0);
}

// DirectSoundCreateBuffer(description, where to store the buffer).
void replaced_DirectSoundCreateBuffer(void) {
    GameCall call;
    const std::uint32_t buffer = createBuffer(call.argument(0));
    GameCall::memory().write32(call.argument(1), buffer);
    call.finish(2, buffer != 0 ? kOk : kOutOfMemory);
}

// IDirectSound CreateSoundBuffer(DirectSound, description, where to store the
// buffer, unused).
void replaced_DirectSound_CreateSoundBuffer(void) {
    GameCall call;
    const std::uint32_t buffer = createBuffer(call.argument(1));
    GameCall::memory().write32(call.argument(2), buffer);
    call.finish(4, buffer != 0 ? kOk : kOutOfMemory);
}

// Release(buffer).
void replaced_SoundBuffer_Release(void) {
    GameCall call;
    buffers.erase(call.argument(0));
    call.finish(1, 0);
}

// SetBufferData(buffer, data, size in bytes).
void replaced_SoundBuffer_SetBufferData(void) {
    GameCall call;
    if (SoundBuffer* buffer = findBuffer(call.argument(0))) {
        buffer->data = call.argument(1);
        buffer->dataBytes = call.argument(2);
    }
    call.finish(3, kOk);
}

// Play(buffer, reserved, reserved, flags).
void replaced_SoundBuffer_Play(void) {
    GameCall call;
    noteNotPlayedYet("Play");
    if (SoundBuffer* buffer = findBuffer(call.argument(0))) {
        buffer->playing = true;
        buffer->looping = (call.argument(3) & kPlayLooping) != 0;
        buffer->startedAt = Clock::now();
    }
    call.finish(4, kOk);
}

// Stop(buffer).
void replaced_SoundBuffer_Stop(void) {
    GameCall call;
    if (SoundBuffer* buffer = findBuffer(call.argument(0))) {
        buffer->playing = false;
    }
    call.finish(1, kOk);
}

// GetStatus(buffer, where to store the status flags).
void replaced_SoundBuffer_GetStatus(void) {
    GameCall call;
    std::uint32_t status = 0;
    if (SoundBuffer* buffer = findBuffer(call.argument(0))) {
        playPosition(*buffer);
        if (buffer->playing) {
            status = kStatusPlaying | (buffer->looping ? kStatusLooping : 0);
        }
    }
    GameCall::memory().write32(call.argument(1), status);
    call.finish(2, kOk);
}

// GetCurrentPosition(buffer, where to store the play position, where to store
// the write position). Either pointer may be 0.
void replaced_SoundBuffer_GetCurrentPosition(void) {
    GameCall call;
    std::uint32_t position = 0;
    if (SoundBuffer* buffer = findBuffer(call.argument(0))) {
        position = playPosition(*buffer);
    }
    auto& memory = GameCall::memory();
    if (call.argument(1) != 0) {
        memory.write32(call.argument(1), position);
    }
    if (call.argument(2) != 0) {
        memory.write32(call.argument(2), position);
    }
    call.finish(3, kOk);
}

// Settings that change how a sound is heard. Recorded later, when there is sound.
void replaced_SoundBuffer_SetVolume(void) {
    acceptSetting("SetVolume", 2);
}
void replaced_SoundBuffer_Method178E3D(void) {
    acceptSetting("Sound buffer method at 0x00178E3D", 2);
}
void replaced_SoundBuffer_SetMixBinVolumes(void) {
    acceptSetting("SetMixBinVolumes", 3);
}
void replaced_SoundBuffer_Method178E79(void) {
    acceptSetting("Sound buffer method at 0x00178E79", 3);
}
void replaced_SoundBuffer_Method178ED5(void) {
    acceptSetting("Sound buffer method at 0x00178ED5", 2);
}
void replaced_SoundBuffer_Method179375(void) {
    acceptSetting("Sound buffer method at 0x00179375", 2);
}

} // extern "C"
