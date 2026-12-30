// See camera_presets.h, and docs/game/camera-presets.md for what was found in the game.
//
// This replaces four small functions of the game (see REPLACED_FUNCTIONS in
// tools/lifter/lift.py). Without a preset they do what the originals did.

#include "camera_presets.h"

#include "game_call.h"

#include "retricky/core/log.h"
#include "retricky/settings/camera_presets.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <memory>
#include <mutex>
#include <numbers>
#include <optional>
#include <string_view>
#include <utility>

namespace camera_presets {
namespace {

using retricky::settings::CameraPreset;
using retricky::settings::kGameCameras;
using retricky::settings::PresetCamera;

// In the game's object for a player's camera: the number chosen with "1P Camera", and
// the view that goes with it.
constexpr std::uint32_t kChosen = 0x10;
constexpr std::uint32_t kMode = 0x428;
constexpr std::uint32_t kChanged = 0x14; // One byte: go there at once, without gliding.

// While either byte is set, the game directs the camera itself.
constexpr std::uint32_t kDirected = 0x3C;
constexpr std::uint32_t kAllDirected = 0x001E26C6;

// The game's four cameras, in the order of "1P Camera": their views, and the names their
// numbers are kept by. Any number after these gives the second view.
constexpr std::array<std::uint32_t, kGameCameras> kModes = {2, 4, 5, 6};
constexpr std::array<std::string_view, kGameCameras> kNames = {"chase board", "chase near",
                                                               "chase far", "chase over"};
constexpr std::uint32_t kEyesMode = 3;

// The method that goes to the view of the chosen number.
constexpr std::uint32_t kShowChosen = 0x0007A6F0;

// The camera files the game has loaded: the addresses of up to three. In each, the
// offset of its first camera, and in each camera, the offset of the next (or -1), the
// offset of its numbers, and its name.
constexpr std::array<std::uint32_t, 3> kFiles = {0x001E26D8, 0x001E26DC, 0x001E26E0};
constexpr std::uint32_t kFirstCamera = 4;
constexpr std::uint32_t kNumbersOffset = 8;
constexpr std::uint32_t kName = 0x10;
constexpr std::uint32_t kNoMore = 0xFFFFFFFF;

// What the game's function that finds a camera also writes in its result.
constexpr std::uint32_t kResultMethods = 0x00195D48;

// A camera's numbers, all of 32 bits. Lengths are in the game's units, angles in radians.
constexpr std::uint32_t kTurnSmoothing = 0x14;
constexpr std::uint32_t kHeight = 0x94;
constexpr std::uint32_t kDistance = 0xCC;
constexpr std::uint32_t kDistanceWithBoost = 0xD0;
constexpr std::uint32_t kDirection = 0xDC;
constexpr std::uint32_t kAngle = 0x100;       // Negative is above the rider.
constexpr std::uint32_t kLowestAngle = 0x10C; // The slope moves the angle between these.
constexpr std::uint32_t kHighestAngle = 0x110;
constexpr std::uint32_t kLookHeight = 0x130;
constexpr std::uint32_t kTilt = 0x138;
constexpr std::uint32_t kFieldOfView = 0x140;
constexpr std::uint32_t kAimSmoothing = 0x144;
constexpr std::size_t kNumberCount = 0x174 / 4;

// The game makes the picture this much of a camera's field of view, from top to bottom.
constexpr float kSeenFieldOfView = 0.875f;

using Numbers = std::array<std::uint32_t, kNumberCount>;

// Numbers the game changes by itself: two for shaking the camera, and two addresses.
bool isTheGames(std::size_t index) {
    constexpr std::array<std::size_t, 4> kOffsets = {0xB8, 0xC4, 0x11C, 0x164};
    return std::find(kOffsets.begin(), kOffsets.end(), index * 4) != kOffsets.end();
}

// Places where the game carries on after it asked for a camera's numbers. In the first,
// esi is the player's camera, and in the others ebx.
constexpr std::uint32_t kPlacingCamera = 0x000793A6;
constexpr std::array<std::uint32_t, 5> kGlidingToCamera = {0x0007949A, 0x000794FE, 0x0007979E,
                                                           0x000797AB, 0x000797B9};
// The same camera again, straight after kPlacingCamera, and to shake it.
constexpr std::array<std::uint32_t, 2> kSameCamera = {0x0007920B, 0x00078440};

// Where the pause menu carries on after it copied the camera's name. ebp is then the
// address of the number on that row.
constexpr std::uint32_t kCopiedCameraName = 0x000D2340;

// Set by the settings menu too, on the window's thread.
std::mutex presetMutex;
std::filesystem::path presetsFolder;
std::shared_ptr<const CameraPreset> chosenPreset;

std::shared_ptr<const CameraPreset> preset() {
    const std::lock_guard lock(presetMutex);
    return chosenPreset;
}

// One of the game's four cameras: its own numbers, and what was last put in their place.
// Only used by the game thread that holds the CPU.
struct GameNumbers {
    std::uint32_t address = 0; // 0 until the game has loaded them.
    Numbers own{};
    std::optional<Numbers> replaced;
};
std::array<GameNumbers, kGameCameras> gameNumbers{};

bool nameIs(std::uint32_t address, std::string_view name) {
    auto& memory = GameCall::memory();
    for (std::size_t i = 0; i < name.size(); ++i) {
        if (memory.read8(address + static_cast<std::uint32_t>(i)) !=
            static_cast<std::uint8_t>(name[i])) {
            return false;
        }
    }
    return memory.read8(address + static_cast<std::uint32_t>(name.size())) == 0;
}

std::string textAt(std::uint32_t address) {
    constexpr std::size_t kLongest = 64;
    std::string text;
    while (text.size() < kLongest) {
        const std::uint8_t letter =
            GameCall::memory().read8(address + static_cast<std::uint32_t>(text.size()));
        if (letter == 0) {
            break;
        }
        text += static_cast<char>(letter);
    }
    return text;
}

// The address of a camera's numbers, or 0 if there is no camera of that name.
std::uint32_t findNumbers(std::string_view name) {
    auto& memory = GameCall::memory();
    for (const std::uint32_t pointer : kFiles) {
        const std::uint32_t file = memory.read32(pointer);
        if (file == 0) {
            continue;
        }
        for (std::uint32_t offset = memory.read32(file + kFirstCamera); offset != kNoMore;
             offset = memory.read32(file + offset)) {
            if (nameIs(file + offset + kName, name)) {
                return file + memory.read32(file + offset + kNumbersOffset);
            }
        }
    }
    return 0;
}

Numbers readNumbers(std::uint32_t address) {
    Numbers numbers{};
    for (std::size_t i = 0; i < numbers.size(); ++i) {
        numbers[i] = GameCall::memory().read32(address + static_cast<std::uint32_t>(i * 4));
    }
    return numbers;
}

void writeNumbers(std::uint32_t address, const Numbers& numbers) {
    for (std::size_t i = 0; i < numbers.size(); ++i) {
        if (!isTheGames(i)) {
            GameCall::memory().write32(address + static_cast<std::uint32_t>(i * 4), numbers[i]);
        }
    }
}

bool sameNumbers(const Numbers& one, const Numbers& other) {
    for (std::size_t i = 0; i < one.size(); ++i) {
        if (one[i] != other[i] && !isTheGames(i)) {
            return false;
        }
    }
    return true;
}

// Finds one of the game's cameras and notes its own numbers. The game loads them again
// now and then: whatever ReTricky did not write is the game's own.
GameNumbers& lookAt(std::size_t which) {
    GameNumbers& numbers = gameNumbers[which];
    const std::uint32_t address = findNumbers(kNames[which]);
    if (address == 0) {
        numbers = {};
        return numbers;
    }

    const Numbers now = readNumbers(address);
    const bool replaced =
        address == numbers.address && numbers.replaced && sameNumbers(now, *numbers.replaced);
    if (!replaced) {
        numbers = {address, now, std::nullopt};
    }
    return numbers;
}

void set(Numbers& numbers, std::uint32_t offset, std::optional<float> value) {
    if (value) {
        numbers[offset / 4] = std::bit_cast<std::uint32_t>(*value);
    }
}

std::optional<float> inRadians(std::optional<float> degrees) {
    if (!degrees) {
        return std::nullopt;
    }
    return *degrees * std::numbers::pi_v<float> / 180;
}

// The numbers for a preset's camera, given those of the game's camera it starts from.
Numbers numbersFor(const PresetCamera& camera, Numbers numbers) {
    set(numbers, kDistance, camera.distance);
    set(numbers, kDistanceWithBoost, camera.distanceWithBoost);
    set(numbers, kHeight, camera.height);
    set(numbers, kDirection, inRadians(camera.direction));
    set(numbers, kLookHeight, camera.lookHeight);
    set(numbers, kTilt, inRadians(camera.tilt));
    set(numbers, kTurnSmoothing, camera.turnSmoothing);
    set(numbers, kAimSmoothing, camera.aimSmoothing);

    if (const auto seen = inRadians(camera.fieldOfView)) {
        set(numbers, kFieldOfView, *seen / kSeenFieldOfView);
    }

    if (const auto above = inRadians(camera.angle)) {
        const float angle = -*above;
        // A steep or low angle has to fit between the limits.
        const float lowest = std::bit_cast<float>(numbers[kLowestAngle / 4]);
        const float highest = std::bit_cast<float>(numbers[kHighestAngle / 4]);
        set(numbers, kAngle, angle);
        set(numbers, kLowestAngle, std::min(lowest, angle));
        set(numbers, kHighestAngle, std::max(highest, angle));
    }
    return numbers;
}

// Which of a preset's cameras goes with a number: the first if there is none.
std::size_t cameraFor(const CameraPreset& preset, std::uint32_t chosen) {
    return chosen < preset.cameras.size() ? chosen : 0;
}

// Puts the right numbers in place for one of the game's cameras: the preset's if a
// player's camera (0: none) is using it, or else the game's own.
void putInPlace(std::size_t which, std::uint32_t camera) {
    auto& memory = GameCall::memory();
    const std::shared_ptr<const CameraPreset> used = preset();
    GameNumbers& numbers = lookAt(which);
    if (numbers.address == 0) {
        return;
    }

    if (used && camera != 0 && memory.read32(camera + kMode) == kModes[which]) {
        const PresetCamera& chosen =
            used->cameras[cameraFor(*used, memory.read32(camera + kChosen))];
        const GameNumbers& start = lookAt(static_cast<std::size_t>(chosen.startFrom));
        if (start.address != 0) {
            const Numbers wanted = numbersFor(chosen, start.own);
            writeNumbers(numbers.address, wanted);
            numbers.replaced = wanted;
            return;
        }
    }

    if (numbers.replaced) {
        writeNumbers(numbers.address, numbers.own);
        numbers.replaced.reset();
    }
}

void showChosen(std::uint32_t camera) {
    RetrickyRegisters before{};
    retricky_read_registers(&before);
    RetrickyRegisters registers = before;
    registers.ecx = camera;
    retricky_write_registers(&registers);
    retricky_call_guest_function(kShowChosen, nullptr, 0);
    retricky_write_registers(&before);
}

} // namespace

void setFolder(const std::filesystem::path& folder) {
    const std::lock_guard lock(presetMutex);
    presetsFolder = folder;
}

void setPreset(const std::string& file) {
    std::filesystem::path folder;
    {
        const std::lock_guard lock(presetMutex);
        folder = presetsFolder;
    }

    std::shared_ptr<const CameraPreset> read;
    if (!file.empty()) {
        auto result = retricky::settings::readCameraPreset(
            retricky::settings::cameraPresetPath(folder, file));
        if (result.preset) {
            const std::string author =
                result.preset->author.empty() ? "" : " by " + result.preset->author;
            retricky::core::logInfo("camera", "Camera preset " + file + ": " + result.preset->name +
                                                  author + ", with " +
                                                  std::to_string(result.preset->cameras.size()) +
                                                  " cameras");
            read = std::make_shared<const CameraPreset>(std::move(*result.preset));
        } else {
            retricky::core::logWarning("camera", "The camera preset " + file +
                                                     " cannot be used: " + result.problem +
                                                     ". The game's own cameras are used");
        }
    }

    const std::lock_guard lock(presetMutex);
    chosenPreset = std::move(read);
}

void checkCamera(std::uint32_t camera) {
    auto& memory = GameCall::memory();
    const std::shared_ptr<const CameraPreset> used = preset();
    if (!used || memory.read32(camera + kChosen) < used->cameras.size() ||
        memory.read8(camera + kDirected) != 0 || memory.read8(kAllDirected) != 0) {
        return;
    }

    memory.write32(camera + kChosen, 0);
    // The view from the rider's eyes stays until its button is let go.
    if (memory.read32(camera + kMode) != kEyesMode) {
        memory.write32(camera + kMode, kModes[0]);
        memory.write8(camera + kChanged, 1);
    }
}

} // namespace camera_presets

extern "C" {

// sub_00074F90(name), a method of a small object that says which camera is meant: finds
// the camera's numbers and keeps their address. Returns the object.
void replaced_FindCameraNumbers(void) {
    using namespace camera_presets;
    GameCall call;
    auto& memory = GameCall::memory();
    const std::string name = textAt(call.argument(0));
    const std::uint32_t from = call.returnAddress();

    const auto which = std::find(kNames.begin(), kNames.end(), name);
    const bool same = std::find(kSameCamera.begin(), kSameCamera.end(), from) != kSameCamera.end();
    if (which != kNames.end() && !same) {
        RetrickyRegisters registers{};
        retricky_read_registers(&registers);
        std::uint32_t camera = 0;
        if (from == kPlacingCamera) {
            camera = registers.esi;
        } else if (std::find(kGlidingToCamera.begin(), kGlidingToCamera.end(), from) !=
                   kGlidingToCamera.end()) {
            camera = registers.ebx;
        }
        putInPlace(static_cast<std::size_t>(which - kNames.begin()), camera);
    }

    memory.write32(call.ecx(), kResultMethods);
    memory.write32(call.ecx() + 4, findNumbers(name));
    call.finish(1, call.ecx());
}

// sub_0007B410(bool back), a method of a player's camera: goes to the previous or next
// camera, and round at the end.
void replaced_ChangeCamera(void) {
    using namespace camera_presets;
    GameCall call;
    auto& memory = GameCall::memory();
    const std::uint32_t camera = call.ecx();
    const bool back = (call.argument(0) & 0xFF) != 0;
    const std::shared_ptr<const CameraPreset> used = preset();
    const auto count = static_cast<std::uint32_t>(used ? used->cameras.size() : kGameCameras);

    std::uint32_t chosen = memory.read32(camera + kChosen);
    if (back) {
        chosen = chosen == 0 || chosen > count ? count - 1 : chosen - 1;
    } else {
        chosen = chosen + 1 < count ? chosen + 1 : 0;
    }
    memory.write32(camera + kChosen, chosen);
    showChosen(camera);
    call.finish(1);
}

// sub_00078200(), a method of a player's camera: the number of the camera in use, for the
// pause menu.
void replaced_CameraInUse(void) {
    using namespace camera_presets;
    GameCall call;
    auto& memory = GameCall::memory();
    if (const std::shared_ptr<const CameraPreset> used = preset()) {
        const std::size_t number = cameraFor(*used, memory.read32(call.ecx() + kChosen));
        call.finish(0, static_cast<std::uint32_t>(number));
        return;
    }

    // Any other view counts as the second.
    const auto mode = std::find(kModes.begin(), kModes.end(), memory.read32(call.ecx() + kMode));
    call.finish(0, mode == kModes.end() ? 1 : static_cast<std::uint32_t>(mode - kModes.begin()));
}

// sub_000AA490(to, from): copies a text of 16-bit letters, up to its closing 0. Returns to.
// The caller removes the arguments.
void replaced_CopyText(void) {
    using namespace camera_presets;
    GameCall call;
    auto& memory = GameCall::memory();
    const std::uint32_t to = call.argument(0);

    if (call.returnAddress() == kCopiedCameraName) {
        if (const std::shared_ptr<const CameraPreset> used = preset()) {
            RetrickyRegisters registers{};
            retricky_read_registers(&registers);
            const std::string& name =
                used->cameras[cameraFor(*used, memory.read32(registers.ebp))].name;
            std::uint32_t address = to;
            for (const char letter : name) {
                memory.write16(address, static_cast<std::uint8_t>(letter));
                address += 2;
            }
            memory.write16(address, 0);
            call.finish(0, to);
            return;
        }
    }

    std::uint32_t offset = 0;
    std::uint16_t letter = 0;
    do {
        letter = memory.read16(call.argument(1) + offset);
        memory.write16(to + offset, letter);
        offset += 2;
    } while (letter != 0);
    call.finish(0, to);
}

} // extern "C"
