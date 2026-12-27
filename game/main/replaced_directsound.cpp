// The game's DirectSound, supplied by ReTricky.
//
// The game was built with the Xbox version of DirectSound, which plays sound
// on the Xbox's own audio chip. A PC has no such chip, so ReTricky replaces the
// DirectSound functions the game calls and plays the sound through SDL3.
//
// The game uses DirectSound "buffers": it creates one, hands it the sound data
// (SetBufferData), then starts it (Play) and stops it (Stop), and asks how far
// it has got (GetStatus, GetCurrentPosition).
//
// SSX Tricky mixes its own sound. It plays six short looping buffers of 16-bit
// samples, one for each speaker of a 5.1 system (picked with
// SetMixBinVolumes), and keeps writing its mix into them just behind where
// they play. ReTricky reads every playing buffer straight from game memory as
// the computer's sound device asks for more, mixes the six speakers down to
// stereo, and moves each buffer's position on by what was read, so the
// game's writing keeps pace with the sound device.
//
// Without a sound device, positions move on with the clock instead, so the
// game still sees its sound play at the right speed.
//
// The game passes each buffer around as a pointer. The original functions
// subtract 0x1C from it to find their object; ReTricky's buffers are small
// blocks of game memory, used only as names for the SoundBuffer records below.

#include "game_call.h"

#include "retricky/core/log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

// The speakers of the Xbox's 5.1 output, in the order of SetMixBinVolumes'
// mask bits.
enum Speaker { kFrontLeft, kFrontRight, kCentre, kLowFrequency, kBackLeft, kBackRight };
constexpr std::size_t kSpeakerCount = 6;

// Volumes are in hundredths of a decibel: 0 is full volume, -10000 silent.
constexpr std::int32_t kSilent = -10000;

constexpr int kOutputRate = 48000; // The Xbox mixes at 48 kHz.

constexpr std::uint16_t kFormatPcm = 0x0001;
constexpr std::uint16_t kFormatXboxAdpcm = 0x0069;

struct SoundFormat {
    std::uint16_t tag = 0;
    std::uint16_t channels = 1;
    std::uint32_t samplesPerSecond = kOutputRate;
    std::uint16_t blockAlign = 2;
    std::uint16_t bitsPerSample = 16;

    bool canBePlayed() const {
        return tag == kFormatPcm && bitsPerSample == 16 && (channels == 1 || channels == 2);
    }
    // How many bytes of sound one second takes.
    double bytesPerSecond() const {
        if (tag == kFormatXboxAdpcm) {
            return samplesPerSecond * 36.0 * channels / 64; // 36 bytes per 64 samples.
        }
        return static_cast<double>(samplesPerSecond) * blockAlign;
    }
};

struct SoundBuffer {
    SoundFormat format;
    std::uint32_t data = 0; // Guest address of the sound data.
    const std::uint8_t* hostData = nullptr;
    std::uint32_t dataBytes = 0;
    bool playing = false;
    bool looping = false;
    double position = 0; // In sample frames from the start of the data.
    std::int32_t volume = 0;
    // Volume on each speaker. Mono sounds start on both front speakers, like
    // on the Xbox; stereo ones send each side to its own speaker (see mix).
    std::array<std::int32_t, kSpeakerCount> speakerVolumes = {0,       0,       kSilent,
                                                              kSilent, kSilent, kSilent};

    std::uint32_t frameBytes() const {
        return format.blockAlign;
    }
    double frameCount() const {
        return frameBytes() == 0 ? 0 : static_cast<double>(dataBytes / frameBytes());
    }
};

// Everything below is shared between the game's threads and the sound
// device's thread, so it is only touched with this held.
std::mutex soundMutex;
std::map<std::uint32_t, SoundBuffer> buffers;
SDL_AudioStream* soundDevice = nullptr;
Clock::time_point lastClockStep{};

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

void noteOnce(const std::string& message) {
    static std::set<std::string> seen;
    if (seen.insert(message).second) {
        retricky::core::logInfo("sound", message);
    }
}

float gainOf(std::int32_t hundredthsOfDecibel) {
    if (hundredthsOfDecibel <= kSilent) {
        return 0;
    }
    return std::pow(10.0f, static_cast<float>(hundredthsOfDecibel) / 2000.0f);
}

// Moves a buffer on by a number of its sample frames. A sound that reaches
// its end without looping stops there.
void moveOn(SoundBuffer& buffer, double frames) {
    const double length = buffer.frameCount();
    if (!buffer.playing || length <= 0) {
        return;
    }

    buffer.position += frames;
    if (buffer.position < length) {
        return;
    }

    if (buffer.looping) {
        buffer.position = std::fmod(buffer.position, length);
    } else {
        buffer.playing = false;
        buffer.position = 0;
    }
}

// The 16-bit sample of one channel at a frame of a buffer, from -1 to 1.
float sampleAt(const SoundBuffer& buffer, std::uint32_t frame, std::uint32_t channel) {
    std::int16_t sample = 0;
    std::memcpy(&sample, buffer.hostData + frame * buffer.frameBytes() + channel * 2, 2);
    return sample / 32768.0f;
}

// Mixes every playing buffer into stereo output frames (left, right, left,
// ...) and moves the buffers on by what was read.
void mix(float* output, int frameCount) {
    std::fill(output, output + frameCount * 2, 0.0f);
    for (auto& [object, buffer] : buffers) {
        if (!buffer.playing || buffer.hostData == nullptr || !buffer.format.canBePlayed()) {
            if (buffer.playing && !buffer.format.canBePlayed()) {
                noteOnce("A sound in format " + std::to_string(buffer.format.tag) +
                         " is not played yet");
            }
            moveOn(buffer,
                   static_cast<double>(frameCount) * buffer.format.samplesPerSecond / kOutputRate);
            continue;
        }

        // How loud each channel of the buffer is on the left and right.
        // Centre goes to both sides, and the back speakers to their side,
        // each a little quieter; the low-frequency speaker is shared too.
        std::array<float, kSpeakerCount> speakers{};
        for (std::size_t s = 0; s < kSpeakerCount; ++s) {
            speakers[s] = gainOf(buffer.volume + buffer.speakerVolumes[s]);
        }
        constexpr float kSide = 0.7071f;
        constexpr float kLowFrequencyShare = 0.5f;
        const float shared =
            kSide * speakers[kCentre] + kLowFrequencyShare * speakers[kLowFrequency];
        const float toLeft = speakers[kFrontLeft] + kSide * speakers[kBackLeft] + shared;
        const float toRight = speakers[kFrontRight] + kSide * speakers[kBackRight] + shared;

        const double step = buffer.format.samplesPerSecond / static_cast<double>(kOutputRate);
        const auto length = static_cast<std::uint32_t>(buffer.frameCount());
        for (int i = 0; i < frameCount && buffer.playing; ++i) {
            const auto frame = std::min(static_cast<std::uint32_t>(buffer.position), length - 1);
            if (buffer.format.channels == 1) {
                const float sample = sampleAt(buffer, frame, 0);
                output[i * 2] += sample * toLeft;
                output[i * 2 + 1] += sample * toRight;
            } else {
                // Stereo: the left channel follows the left speakers' volume.
                output[i * 2] += sampleAt(buffer, frame, 0) * toLeft;
                output[i * 2 + 1] += sampleAt(buffer, frame, 1) * toRight;
            }

            moveOn(buffer, step);
        }
    }

    // Several speakers land on each side, so the mix is turned down a little
    // to keep loud moments (the intro video) from clipping.
    constexpr float kDownmixLevel = 0.7f;
    for (int i = 0; i < frameCount * 2; ++i) {
        output[i] = std::clamp(output[i] * kDownmixLevel, -1.0f, 1.0f);
    }
}

// Called on the sound device's thread when it needs more sound.
void SDLCALL fillSoundDevice(void*, SDL_AudioStream* stream, int bytesNeeded, int) {
    const int frameCount = bytesNeeded / static_cast<int>(2 * sizeof(float));
    if (frameCount <= 0) {
        return;
    }
    static std::vector<float> output;
    output.resize(static_cast<std::size_t>(frameCount) * 2);
    {
        std::lock_guard lock(soundMutex);
        mix(output.data(), frameCount);
    }
    SDL_PutAudioStreamData(stream, output.data(), frameCount * static_cast<int>(2 * sizeof(float)));
}

void openSoundDevice() {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        retricky::core::logWarning("sound", std::string("No sound: ") + SDL_GetError());
        return;
    }

    // Ask for small pieces (about 10 ms), as the game's buffers are short.
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512");
    SDL_AudioSpec spec{};
    spec.format = SDL_AUDIO_F32;
    spec.channels = 2;
    spec.freq = kOutputRate;
    soundDevice = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                            fillSoundDevice, nullptr);
    if (soundDevice == nullptr) {
        retricky::core::logWarning("sound", std::string("No sound device: ") + SDL_GetError());
        return;
    }

    SDL_ResumeAudioStreamDevice(soundDevice);
    retricky::core::logInfo("sound",
                            std::string("Playing sound through ") + SDL_GetCurrentAudioDriver());
}

// Without a sound device, moves every buffer on by the time since this was
// last called.
void moveOnWithClock() {
    if (soundDevice != nullptr) {
        return;
    }
    const Clock::time_point now = Clock::now();
    const double seconds = std::chrono::duration<double>(now - lastClockStep).count();
    lastClockStep = now;
    for (auto& [object, buffer] : buffers) {
        moveOn(buffer, seconds * buffer.format.samplesPerSecond);
    }
}

SoundFormat readFormat(std::uint32_t address) {
    auto& memory = GameCall::memory();
    SoundFormat format;
    const std::uint32_t first = memory.read32(address);
    format.tag = static_cast<std::uint16_t>(first & 0xFFFF);
    format.channels = static_cast<std::uint16_t>(first >> 16);
    format.samplesPerSecond = memory.read32(address + 4);
    const std::uint32_t third = memory.read32(address + 12);
    format.blockAlign = static_cast<std::uint16_t>(third & 0xFFFF);
    format.bitsPerSample = static_cast<std::uint16_t>(third >> 16);
    if (format.tag == kFormatPcm && format.blockAlign == 0) {
        format.blockAlign = static_cast<std::uint16_t>(format.channels * format.bitsPerSample / 8);
    }
    return format;
}

// Creates a buffer from a DSBUFFERDESC (size, flags, buffer bytes, format, ...).
// The format is copied: the game keeps it on its stack.
std::uint32_t createBuffer(std::uint32_t description) {
    auto& memory = GameCall::memory();

    const std::uint32_t object = newObject();
    if (object == 0) {
        return 0;
    }

    SoundBuffer buffer;
    if (description != 0) {
        const std::uint32_t format = memory.read32(description + 0x0C);
        if (format != 0) {
            buffer.format = readFormat(format);
        }
    }

    buffers[object] = buffer;
    return object;
}

SoundBuffer* findBuffer(std::uint32_t object) {
    const auto found = buffers.find(object);
    return found == buffers.end() ? nullptr : &found->second;
}

// Methods the game calls whose meaning isn't known yet, with only 0 seen as
// their value.
void acceptSetting(const char* name, std::uint32_t stackArgumentCount) {
    GameCall call;
    noteOnce(std::string(name) + " called (not used)");
    call.finish(stackArgumentCount, kOk);
}

} // namespace

extern "C" {

// DirectSoundCreate(device, where to store the DirectSound object, unused).
void replaced_DirectSoundCreate(void) {
    GameCall call;
    if (directSoundObject == 0) {
        directSoundObject = newObject();
        lastClockStep = Clock::now();
        openSoundDevice();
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
    std::lock_guard lock(soundMutex);
    const std::uint32_t buffer = createBuffer(call.argument(0));
    GameCall::memory().write32(call.argument(1), buffer);
    call.finish(2, buffer != 0 ? kOk : kOutOfMemory);
}

// IDirectSound CreateSoundBuffer(DirectSound, description, where to store the
// buffer, unused).
void replaced_DirectSound_CreateSoundBuffer(void) {
    GameCall call;
    std::lock_guard lock(soundMutex);
    const std::uint32_t buffer = createBuffer(call.argument(1));
    GameCall::memory().write32(call.argument(2), buffer);
    call.finish(4, buffer != 0 ? kOk : kOutOfMemory);
}

// Release(buffer).
void replaced_SoundBuffer_Release(void) {
    GameCall call;
    std::lock_guard lock(soundMutex);
    buffers.erase(call.argument(0));
    call.finish(1, 0);
}

// SetBufferData(buffer, data, size in bytes).
void replaced_SoundBuffer_SetBufferData(void) {
    GameCall call;
    auto& memory = GameCall::memory();
    std::lock_guard lock(soundMutex);
    if (SoundBuffer* buffer = findBuffer(call.argument(0))) {
        buffer->data = call.argument(1);
        buffer->dataBytes = call.argument(2);
        buffer->position = 0;
        const bool readable =
            buffer->dataBytes != 0 && memory.isRangeCommitted(buffer->data, buffer->dataBytes);
        buffer->hostData =
            readable ? reinterpret_cast<const std::uint8_t*>(memory.hostPointer(buffer->data))
                     : nullptr;
    }
    call.finish(3, kOk);
}

// Play(buffer, reserved, reserved, flags).
void replaced_SoundBuffer_Play(void) {
    GameCall call;
    std::lock_guard lock(soundMutex);
    moveOnWithClock();
    if (SoundBuffer* buffer = findBuffer(call.argument(0))) {
        buffer->playing = true;
        buffer->looping = (call.argument(3) & kPlayLooping) != 0;
    }
    call.finish(4, kOk);
}

// Stop(buffer).
void replaced_SoundBuffer_Stop(void) {
    GameCall call;
    std::lock_guard lock(soundMutex);
    moveOnWithClock();
    if (SoundBuffer* buffer = findBuffer(call.argument(0))) {
        buffer->playing = false;
    }
    call.finish(1, kOk);
}

// GetStatus(buffer, where to store the status flags).
void replaced_SoundBuffer_GetStatus(void) {
    GameCall call;
    std::uint32_t status = 0;
    {
        std::lock_guard lock(soundMutex);
        moveOnWithClock();
        if (SoundBuffer* buffer = findBuffer(call.argument(0))) {
            if (buffer->playing) {
                status = kStatusPlaying | (buffer->looping ? kStatusLooping : 0);
            }
        }
    }
    GameCall::memory().write32(call.argument(1), status);
    call.finish(2, kOk);
}

// GetCurrentPosition(buffer, where to store the play position, where to store
// the write position). Either pointer may be 0. Both are where ReTricky has
// read up to: everything after it may still be written.
void replaced_SoundBuffer_GetCurrentPosition(void) {
    GameCall call;
    std::uint32_t position = 0;
    {
        std::lock_guard lock(soundMutex);
        moveOnWithClock();

        if (SoundBuffer* buffer = findBuffer(call.argument(0))) {
            position = static_cast<std::uint32_t>(buffer->position) * buffer->frameBytes();
        }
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

// SetVolume(buffer, volume in hundredths of a decibel).
void replaced_SoundBuffer_SetVolume(void) {
    GameCall call;
    std::lock_guard lock(soundMutex);
    if (SoundBuffer* buffer = findBuffer(call.argument(0))) {
        buffer->volume = static_cast<std::int32_t>(call.argument(1));
    }
    call.finish(2, kOk);
}

// SetMixBinVolumes(buffer, mask of speakers, their volumes): one volume for
// each bit set in the mask, lowest bit first.
void replaced_SoundBuffer_SetMixBinVolumes(void) {
    GameCall call;
    auto& memory = GameCall::memory();
    std::lock_guard lock(soundMutex);

    if (SoundBuffer* buffer = findBuffer(call.argument(0))) {
        const std::uint32_t mask = call.argument(1);
        std::uint32_t volume = call.argument(2);
        for (std::size_t speaker = 0; speaker < kSpeakerCount; ++speaker) {
            if ((mask & (1u << speaker)) != 0) {
                buffer->speakerVolumes[speaker] = static_cast<std::int32_t>(memory.read32(volume));
                volume += 4;
            }
        }
    }

    call.finish(3, kOk);
}

void replaced_SoundBuffer_Method178E3D(void) {
    acceptSetting("Sound buffer method at 0x00178E3D", 2);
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
