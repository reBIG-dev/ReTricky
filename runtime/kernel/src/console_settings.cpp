// The console's own settings (language, video, audio, region), which games
// read with ExQueryNonVolatileSetting. On the Xbox they live in a small
// EEPROM; ReTricky answers as a North American console set to English.
//
// Later the launcher's settings (language, widescreen, 480p) will feed into
// these answers.

#include "kernel_context.h"
#include "kernel_functions.h"

#include "retricky/core/log.h"

#include <algorithm>

namespace retricky::kernel {

namespace {

// Setting numbers (XC_*).
constexpr std::uint32_t kLanguage = 0x07;
constexpr std::uint32_t kVideo = 0x08;
constexpr std::uint32_t kAudio = 0x09;
constexpr std::uint32_t kParentalControlGames = 0x0A;
constexpr std::uint32_t kParentalControlPassword = 0x0B;
constexpr std::uint32_t kParentalControlMovies = 0x0C;
constexpr std::uint32_t kMisc = 0x11;
constexpr std::uint32_t kDvdRegion = 0x12;
constexpr std::uint32_t kFactoryAvRegion = 0x103;
constexpr std::uint32_t kFactoryGameRegion = 0x104;

// Value types, as in the Windows registry.
constexpr std::uint32_t kTypeBinary = 3;
constexpr std::uint32_t kTypeNumber = 4;

constexpr std::uint32_t kStatusBufferTooSmall = 0xC0000023;

struct Setting {
    std::uint32_t type = kTypeBinary;
    std::uint32_t value = 0;
};

Setting settingFor(std::uint32_t index) {
    switch (index) {
    case kLanguage:
        return {kTypeNumber, 1}; // English
    case kVideo:
        return {kTypeNumber, 0}; // 4:3, no 480p/720p/1080i
    case kAudio:
        return {kTypeNumber, 0}; // Stereo
    case kParentalControlGames:
    case kParentalControlPassword:
    case kParentalControlMovies:
    case kMisc:
        return {kTypeNumber, 0}; // No restrictions, nothing set
    case kDvdRegion:
        return {kTypeNumber, 1}; // Region 1 (North America)
    case kFactoryAvRegion:
        return {kTypeNumber, 0x00400100}; // NTSC-M at 60 Hz
    case kFactoryGameRegion:
        return {kTypeNumber, 1}; // North America
    default:
        // Time zone and network settings: all zeros means "not set".
        return {kTypeBinary, 0};
    }
}

} // namespace

std::uint64_t ExQueryNonVolatileSetting(KernelCall& call) {
    // (index, type out, value out, value length, result length out)
    const std::uint32_t index = call.argument(0);
    const std::uint32_t typeOut = call.argument(1);
    const std::uint32_t valueOut = call.argument(2);
    const std::uint32_t length = call.argument(3);
    const std::uint32_t resultLengthOut = call.argument(4);

    const Setting setting = settingFor(index);
    const std::uint32_t size = setting.type == kTypeNumber ? 4 : length;
    if (length < size) {
        return kStatusBufferTooSmall;
    }

    memory().fill(valueOut, length, 0);
    if (setting.type == kTypeNumber) {
        memory().write32(valueOut, setting.value);
    }

    if (typeOut != 0) {
        memory().write32(typeOut, setting.type);
    }

    if (resultLengthOut != 0) {
        memory().write32(resultLengthOut, size);
    }

    core::logDebug("kernel", "Console setting " + core::hex32(index) + " read");
    return status::kSuccess;
}

} // namespace retricky::kernel
