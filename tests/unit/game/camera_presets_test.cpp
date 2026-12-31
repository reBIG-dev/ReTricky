#include "camera_presets.h"

#include "retricky/core/guest_memory.h"
#include "retricky/kernel/guest_registers.h"
#include "retricky/kernel/kernel.h"

#include "simple_test.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <optional>
#include <string>

using retricky::core::GuestMemory;

extern "C" {
void replaced_FindCameraNumbers(void);
void replaced_ChangeCamera(void);
void replaced_CameraInUse(void);
void replaced_CopyText(void);
}

// The game's memory, registers and code are stand-ins here.
namespace {
GuestMemory* gameMemory = nullptr;
RetrickyRegisters registers{};
int timesShown = 0;
bool isPaused = false;
int timesPlaced = 0;
} // namespace

GuestMemory* retricky::kernel::installedMemory() {
    return gameMemory;
}
extern "C" void retricky_read_registers(RetrickyRegisters* out) {
    *out = registers;
}
extern "C" void retricky_write_registers(const RetrickyRegisters* in) {
    registers = *in;
}

namespace {

constexpr std::uint32_t kPlacing = 0x000793A6;
constexpr std::uint32_t kGliding = 0x0007949A;
constexpr std::uint32_t kSomewhereElse = 0x00012345;
constexpr std::uint32_t kPauseMenu = 0x000D2340;

// Places of our own in the game's memory.
constexpr std::uint32_t kStack = 0x00300000;
constexpr std::uint32_t kFile = 0x00301000;
constexpr std::uint32_t kCamera = 0x00304000;
constexpr std::uint32_t kOtherCamera = 0x00304800;
constexpr std::uint32_t kText = 0x00305000;
constexpr std::uint32_t kCopy = 0x00305200;
constexpr std::uint32_t kResult = 0x00305400;
constexpr std::uint32_t kRow = 0x00305500;
constexpr std::uint32_t kGameState = 0x00305600;
constexpr std::uint32_t kRace = 0x00305E00;
constexpr std::uint32_t kPauses = 0x00305F00;
constexpr std::uint32_t kMethods = 0x00305F10;
constexpr std::uint32_t kPlaceMethod = 0x0007ADF0;

// For each player: the rider, what the player's buttons do, and their controller.
constexpr std::array<std::uint32_t, 2> kRiders = {0x00306000, 0x00307000};
constexpr std::array<std::uint32_t, 2> kButtons = {0x00306900, 0x00307900};
constexpr std::array<std::uint32_t, 2> kControllers = {0x00306A00, 0x00307A00};

constexpr std::array<const char*, 5> kNames = {"chase board", "chase near", "chase far",
                                               "chase over", "chase eyes"};
constexpr std::array<std::uint32_t, 4> kModes = {2, 4, 5, 6};
constexpr std::uint32_t kEntrySize = 0x200;

std::filesystem::path game() {
    return std::filesystem::temp_directory_path() / "retricky-camera-preset-in-game-test";
}

std::filesystem::path folder() {
    return game() / "mods/ui/camera";
}

std::uint32_t numbersOf(std::size_t which) {
    return kFile + 0x10 + static_cast<std::uint32_t>(which) * kEntrySize + 0x20;
}

float number(std::size_t which, std::uint32_t offset) {
    return std::bit_cast<float>(gameMemory->read32(numbersOf(which) + offset));
}

bool near(float one, double other) {
    return std::abs(static_cast<double>(one) - other) < 0.001;
}

void writeText(std::uint32_t address, const std::string& text) {
    for (std::size_t i = 0; i <= text.size(); ++i) {
        gameMemory->write8(address + static_cast<std::uint32_t>(i),
                           static_cast<std::uint8_t>(text.c_str()[i]));
    }
}

// The game's cameras: number n of camera c is c * 1000 + n, and its limits -1.25 and 0.5.
void loadCameras() {
    gameMemory->write32(0x001E26D8, kFile);
    gameMemory->write32(kFile + 4, 0x10);
    for (std::size_t which = 0; which < kNames.size(); ++which) {
        const std::uint32_t offset = 0x10 + static_cast<std::uint32_t>(which) * kEntrySize;
        const bool last = which + 1 == kNames.size();
        gameMemory->write32(kFile + offset, last ? 0xFFFFFFFF : offset + kEntrySize);
        gameMemory->write32(kFile + offset + 8, offset + 0x20);
        writeText(kFile + offset + 0x10, kNames[which]);
        for (std::uint32_t i = 0; i < 0x174 / 4; ++i) {
            gameMemory->write32(numbersOf(which) + i * 4,
                                std::bit_cast<std::uint32_t>(static_cast<float>(which * 1000 + i)));
        }
        gameMemory->write32(numbersOf(which) + 0x10C, std::bit_cast<std::uint32_t>(-1.25f));
        gameMemory->write32(numbersOf(which) + 0x110, std::bit_cast<std::uint32_t>(0.5f));
    }
}

void call(void (*function)(), std::uint32_t returnAddress, std::uint32_t ecx,
          std::initializer_list<std::uint32_t> arguments, std::uint32_t removed) {
    registers.ecx = ecx;
    registers.esp = kStack;
    std::uint32_t address = kStack;
    gameMemory->write32(address, returnAddress);
    for (const std::uint32_t argument : arguments) {
        address += 4;
        gameMemory->write32(address, argument);
    }
    function();
    CHECK_EQUAL(registers.esp, kStack + 4 + removed * 4);
}

// The game asks for the numbers of a camera by name, from a place in its code.
void find(std::size_t which, std::uint32_t from, std::uint32_t camera) {
    writeText(kText, kNames[which]);
    registers.esi = from == kPlacing ? camera : 0;
    registers.ebx = from == kGliding ? camera : 0;
    call(replaced_FindCameraNumbers, from, kResult, {kText}, 1);
    CHECK_EQUAL(registers.eax, kResult);
    CHECK_EQUAL(gameMemory->read32(kResult), std::uint32_t{0x00195D48});
    CHECK_EQUAL(gameMemory->read32(kResult + 4), numbersOf(which));
}

void choose(std::uint32_t camera, std::uint32_t chosen) {
    gameMemory->write32(camera + 0x10, chosen);
    gameMemory->write32(camera + 0x428, chosen < 4 ? kModes[chosen] : 4);
}

void change(bool back) {
    call(replaced_ChangeCamera, kSomewhereElse, kCamera, {back ? 1u : 0u}, 1);
}

std::uint32_t chosen() {
    return gameMemory->read32(kCamera + 0x10);
}

std::string copied() {
    std::string text;
    for (std::uint32_t at = kCopy; gameMemory->read16(at) != 0; at += 2) {
        text += static_cast<char>(gameMemory->read16(at));
    }
    return text;
}

void startAgain() {
    for (std::uint32_t at = kStack; at < kStack + 0x8000; at += 4) {
        gameMemory->write32(at, 0);
    }
    loadCameras();
    timesShown = 0;
    timesPlaced = 0;
    isPaused = false;
    gameMemory->write32(0x001E3C7C, 0);
    camera_presets::setUserData(game() / "user-data");
    camera_presets::setPreset("");
    camera_presets::setChangeButton(std::nullopt);
    camera_presets::showChange();
    for (std::size_t which = 0; which < 4; ++which) {
        find(which, kSomewhereElse, 0);
    }
}

void withoutAPresetNothingChanges() {
    startAgain();
    std::array<std::uint32_t, kNames.size() * kEntrySize / 4> before{};
    for (std::size_t i = 0; i < before.size(); ++i) {
        before[i] = gameMemory->read32(kFile + 0x10 + static_cast<std::uint32_t>(i * 4));
    }
    for (std::uint32_t which = 0; which < 4; ++which) {
        choose(kCamera, which);
        find(which, kPlacing, kCamera);
        find(which, kGliding, kCamera);
        camera_presets::checkCamera(kCamera);
        CHECK_EQUAL(chosen(), which);
        call(replaced_CameraInUse, kSomewhereElse, kCamera, {}, 0);
        CHECK_EQUAL(registers.eax, which);
    }
    find(4, kPlacing, kCamera);
    for (std::size_t i = 0; i < before.size(); ++i) {
        CHECK_EQUAL(gameMemory->read32(kFile + 0x10 + static_cast<std::uint32_t>(i * 4)),
                    before[i]);
    }

    // A view of another kind counts as the second.
    gameMemory->write32(kCamera + 0x428, 3);
    call(replaced_CameraInUse, kSomewhereElse, kCamera, {}, 0);
    CHECK_EQUAL(registers.eax, std::uint32_t{1});

    // It goes round after four.
    choose(kCamera, 3);
    change(false);
    CHECK_EQUAL(chosen(), std::uint32_t{0});
    change(true);
    CHECK_EQUAL(chosen(), std::uint32_t{3});
    CHECK_EQUAL(timesShown, 2);
}

void anUnknownCameraIsNotFound() {
    startAgain();
    writeText(kText, "nothing");
    call(replaced_FindCameraNumbers, kPlacing, kResult, {kText}, 1);
    CHECK_EQUAL(gameMemory->read32(kResult + 4), std::uint32_t{0});
}

void aPresetsNumbersTakeTheirPlace() {
    startAgain();
    camera_presets::setPreset("mine.toml");
    choose(kCamera, 0);
    find(0, kPlacing, kCamera);
    CHECK(near(number(0, 0xCC), 321));                            // distance
    CHECK(near(number(0, 0x100), -1.3963));                       // angle: 80 degrees
    CHECK(near(number(0, 0x10C), -1.3963));                       // Its limit makes room.
    CHECK(near(number(0, 0x110), 0.5));                           // The other stays.
    CHECK(near(number(0, 0x140), 90 * 3.14159265 / 180 / 0.875)); // field of view
    CHECK(near(number(0, 0x94), 2000 + 0x94 / 4));                // The rest is the Far Cam's,
    CHECK(near(number(0, 0xB8), 0xB8 / 4));                       // but not the shaking,
    CHECK(near(number(0, 0x11C), 0x11C / 4));                     // or the addresses.
    CHECK(near(number(2, 0xCC), 2000 + 0xCC / 4)); // The Far Cam itself is as it was.

    // Anything else that asks gets the game's own.
    find(0, kSomewhereElse, 0);
    CHECK(near(number(0, 0xCC), 0xCC / 4));
    CHECK(near(number(0, 0x10C), -1.25));
}

void aChangeCountsAtOnce() {
    startAgain();
    camera_presets::setPreset("mine.toml");
    choose(kCamera, 0);
    find(0, kPlacing, kCamera);
    camera_presets::setPreset("");
    find(0, kPlacing, kCamera);
    CHECK(near(number(0, 0xCC), 0xCC / 4));

    // A file that is not there, or is broken, counts as none.
    for (const char* file : {"missing.toml", "broken.toml"}) {
        camera_presets::setPreset(file);
        find(0, kPlacing, kCamera);
        CHECK(near(number(0, 0xCC), 0xCC / 4));
    }
}

void eachPlayerHasTheirOwnCamera() {
    startAgain();
    camera_presets::setPreset("mine.toml");
    choose(kCamera, 4); // The fifth and sixth share a view.
    choose(kOtherCamera, 5);
    for (int frame = 0; frame < 3; ++frame) {
        find(1, kPlacing, kCamera);
        CHECK(near(number(1, 0xCC), 500));
        find(1, kPlacing, kOtherCamera);
        CHECK(near(number(1, 0xCC), 600));
    }
    find(1, kGliding, kCamera);
    CHECK(near(number(1, 0xCC), 500));
}

void camerasTheGameLoadsAgainAreItsOwn() {
    startAgain();
    camera_presets::setPreset("mine.toml");
    choose(kCamera, 0);
    find(0, kPlacing, kCamera);
    loadCameras();
    gameMemory->write32(numbersOf(0) + 0xCC, std::bit_cast<std::uint32_t>(77.0f));
    find(0, kPlacing, kCamera);
    CHECK(near(number(0, 0xCC), 321));
    camera_presets::setPreset("");
    find(0, kPlacing, kCamera);
    CHECK(near(number(0, 0xCC), 77));
}

void theOptionGoesThroughAllCameras() {
    startAgain();
    camera_presets::setPreset("mine.toml");
    choose(kCamera, 0);
    for (std::uint32_t expected : {1u, 2u, 3u, 4u, 5u, 0u}) {
        change(false);
        CHECK_EQUAL(chosen(), expected);
        call(replaced_CameraInUse, kSomewhereElse, kCamera, {}, 0);
        CHECK_EQUAL(registers.eax, expected);
    }
    change(true);
    CHECK_EQUAL(chosen(), std::uint32_t{5});
}

void aCameraThatIsNotThereBecomesTheFirst() {
    startAgain();
    camera_presets::setPreset("my-mod/camera/single.toml");
    choose(kCamera, 3);
    camera_presets::checkCamera(kCamera);
    CHECK_EQUAL(chosen(), std::uint32_t{0});
    CHECK_EQUAL(gameMemory->read32(kCamera + 0x428), std::uint32_t{2});
    CHECK_EQUAL(gameMemory->read8(kCamera + 0x14), 1);

    // Not while the game directs the camera.
    choose(kCamera, 3);
    gameMemory->write8(kCamera + 0x3C, 1);
    camera_presets::checkCamera(kCamera);
    CHECK_EQUAL(chosen(), std::uint32_t{3});
}

void thePauseMenuShowsTheName() {
    startAgain();
    const std::string own = "Near Cam";
    for (std::size_t i = 0; i <= own.size(); ++i) {
        gameMemory->write16(kText + static_cast<std::uint32_t>(i * 2),
                            static_cast<std::uint8_t>(own.c_str()[i]));
    }
    registers.ebp = kRow;
    gameMemory->write32(kRow, 5);
    call(replaced_CopyText, kPauseMenu, 0, {kCopy, kText}, 0);
    CHECK_EQUAL(copied(), own);
    CHECK_EQUAL(registers.eax, kCopy);

    camera_presets::setPreset("mine.toml");
    call(replaced_CopyText, kPauseMenu, 0, {kCopy, kText}, 0);
    CHECK_EQUAL(copied(), std::string("Six"));
    CHECK_EQUAL(registers.eax, kCopy);

    gameMemory->write32(kRow, 99);
    call(replaced_CopyText, kPauseMenu, 0, {kCopy, kText}, 0);
    CHECK_EQUAL(copied(), std::string("One"));

    // Every other text is copied as it is.
    call(replaced_CopyText, kSomewhereElse, 0, {kCopy, kText}, 0);
    CHECK_EQUAL(copied(), own);
}

// A race of two players, in the Near and Far Cams.
void startRace() {
    startAgain();
    gameMemory->write32(0x001E3C7C, kGameState);
    gameMemory->write32(kGameState + 0x72C, kRace);
    gameMemory->write32(kRace + 0x38, kPauses);
    gameMemory->write32(kMethods + 4, kPlaceMethod);
    gameMemory->write32(0x001E26C0, 2);
    gameMemory->write32(0x001E26B0, kCamera);
    gameMemory->write32(0x001E26B4, kOtherCamera);
    for (const std::uint32_t camera : {kCamera, kOtherCamera}) {
        gameMemory->write32(camera, kMethods);
    }
    choose(kCamera, 0);
    choose(kOtherCamera, 2);
}

// The distance each player last saw: their camera keeps it here at each placing.
float seen(std::uint32_t camera) {
    return std::bit_cast<float>(gameMemory->read32(camera + 0x47C));
}

void place(std::uint32_t camera) {
    const std::uint32_t mode = gameMemory->read32(camera + 0x428);
    for (std::size_t which = 0; which < kModes.size(); ++which) {
        if (kModes[which] == mode) {
            find(which, kPlacing, camera);
            gameMemory->write32(camera + 0x47C, gameMemory->read32(numbersOf(which) + 0xCC));
        }
    }
    ++timesPlaced;
}

std::array<std::uint32_t, 4 * 0x174 / 4> allNumbers() {
    std::array<std::uint32_t, 4 * 0x174 / 4> all{};
    for (std::uint32_t i = 0; i < all.size(); ++i) {
        const std::uint32_t inOne = 0x174 / 4;
        all[i] = gameMemory->read32(numbersOf(i / inOne) + i % inOne * 4);
    }
    return all;
}

void switchingBackAndForthKeepsEveryNumber() {
    startRace();
    const auto before = allNumbers();
    for (int time = 0; time < 5; ++time) {
        camera_presets::setPreset("mine.toml");
        camera_presets::showChange();
        place(kCamera);
        place(kOtherCamera);
        CHECK(near(seen(kCamera), 321));
        CHECK(allNumbers() != before);

        camera_presets::setPreset("");
        camera_presets::showChange();
        place(kCamera);
        place(kOtherCamera);
        CHECK(allNumbers() == before);
        CHECK(near(seen(kCamera), 0xCC / 4));
        CHECK(near(seen(kOtherCamera), 2000 + 0xCC / 4));
    }
}

void aNumberTheGameChangesDoesNotKeepThePreset() {
    startRace();
    auto expected = allNumbers();
    camera_presets::setPreset("mine.toml");
    place(kCamera);
    // The game changes one number of the camera that a preset is in the place of.
    gameMemory->write32(numbersOf(0) + 0x20, 1234);
    expected[0x20 / 4] = 1234;
    place(kCamera);
    camera_presets::setPreset("");
    place(kCamera);
    CHECK(allNumbers() == expected);
}

void aChangeShowsWhilePaused() {
    startRace();
    place(kCamera);
    place(kOtherCamera);
    isPaused = true;
    timesPlaced = 0;
    for (int time = 0; time < 3; ++time) {
        camera_presets::setPreset("mine.toml");
        camera_presets::showChange();
        CHECK(near(seen(kCamera), 321));
        camera_presets::setPreset("");
        camera_presets::showChange();
        CHECK(near(seen(kCamera), 0xCC / 4));
        CHECK(near(seen(kOtherCamera), 2000 + 0xCC / 4));
    }
    CHECK_EQUAL(timesPlaced, 12);

    // Only a change does this. While racing, the game places the cameras itself.
    camera_presets::showChange();
    CHECK_EQUAL(timesPlaced, 12);
    isPaused = false;
    gameMemory->write8(kCamera + 0x14, 0);
    camera_presets::setPreset("mine.toml");
    camera_presets::showChange();
    CHECK_EQUAL(timesPlaced, 12);
    CHECK_EQUAL(gameMemory->read8(kCamera + 0x14), 1);
}

void aChangeGoesToACameraThatIsThere() {
    startRace();
    camera_presets::setPreset("mine.toml");
    choose(kCamera, 5);
    isPaused = true;
    // The game has no sixth camera: it shows its second.
    camera_presets::setPreset("");
    camera_presets::showChange();
    CHECK_EQUAL(chosen(), std::uint32_t{1});
    CHECK(near(seen(kCamera), 1000 + 0xCC / 4));

    choose(kCamera, 3);
    camera_presets::setPreset("my-mod/camera/single.toml");
    camera_presets::showChange();
    CHECK_EQUAL(chosen(), std::uint32_t{0});
    CHECK_EQUAL(gameMemory->read32(kCamera + 0x428), std::uint32_t{2});

    // A camera the game directs, and one it looks from the rider's eyes with, stay.
    choose(kCamera, 0);
    gameMemory->write8(kCamera + 0x3C, 1);
    gameMemory->write32(kOtherCamera + 0x428, 3);
    gameMemory->write8(kCamera + 0x14, 0);
    camera_presets::setPreset("mine.toml");
    camera_presets::showChange();
    CHECK_EQUAL(gameMemory->read8(kCamera + 0x14), 0);
    CHECK_EQUAL(gameMemory->read32(kOtherCamera + 0x428), std::uint32_t{3});
}

void aChangeInTheMenusTouchesNoCamera() {
    startRace();
    gameMemory->write32(kGameState + 0x72C, 0);
    camera_presets::setPreset("mine.toml");
    camera_presets::showChange();
    CHECK_EQUAL(timesPlaced, 0);
    CHECK_EQUAL(gameMemory->read8(kCamera + 0x14), 0);
    // It counts in the race that follows.
    place(kCamera);
    CHECK(near(seen(kCamera), 321));
}

// The buttons each player holds, as the game numbers them.
constexpr std::uint32_t kTriangle = 0x20;
constexpr std::uint32_t kCircle = 0x40;
constexpr std::uint32_t kLeftStickClick = 0x4000;
constexpr std::uint32_t kRightStickClick = 0x2000;
constexpr std::uint32_t kAllOthers = 0x06000F9F; // The game uses these in a race.

void startRaceWithControllers() {
    startRace();
    for (std::size_t player = 0; player < kRiders.size(); ++player) {
        gameMemory->write32(kRiders[player] + 0x86C, kButtons[player]);
        gameMemory->write32(kButtons[player] + 4, kControllers[player]);
    }
}

// One frame of the race in which the players hold these buttons.
void hold(std::uint32_t first, std::uint32_t second = 0) {
    const std::array<std::uint32_t, 2> held = {first, second};
    const std::array<std::uint32_t, 2> cameras = {kCamera, kOtherCamera};
    for (std::size_t player = 0; player < kRiders.size(); ++player) {
        const std::uint32_t controller = kControllers[player];
        gameMemory->write32(controller + 8, gameMemory->read32(controller + 0xC));
        gameMemory->write32(controller + 0xC, held[player]);
        camera_presets::changeOnPress(cameras[player], kRiders[player]);
    }
}

std::uint32_t chosenByTheOther() {
    return gameMemory->read32(kOtherCamera + 0x10);
}

void aPressGoesToTheNextCamera() {
    using retricky::settings::Control;
    startRaceWithControllers();
    camera_presets::setChangeButton(Control::kB);
    for (const std::uint32_t expected : {1u, 2u, 3u, 0u}) {
        hold(kCircle);
        CHECK_EQUAL(chosen(), expected);
        hold(kCircle | kAllOthers); // Holding it longer does no more.
        CHECK_EQUAL(chosen(), expected);
        hold(0);
        CHECK_EQUAL(chosen(), expected);
    }
    CHECK_EQUAL(timesShown, 4);
    CHECK_EQUAL(chosenByTheOther(), std::uint32_t{2});

    // As many as the preset has.
    camera_presets::setPreset("mine.toml");
    for (const std::uint32_t expected : {1u, 2u, 3u, 4u, 5u, 0u}) {
        hold(kCircle);
        hold(0);
        CHECK_EQUAL(chosen(), expected);
    }
}

void eachPlayersButtonChangesTheirCamera() {
    startRaceWithControllers();
    camera_presets::setChangeButton(retricky::settings::Control::kB);
    hold(0, kCircle);
    CHECK_EQUAL(chosen(), std::uint32_t{0});
    CHECK_EQUAL(chosenByTheOther(), std::uint32_t{3});
    hold(kCircle, kCircle);
    CHECK_EQUAL(chosen(), std::uint32_t{1});
    CHECK_EQUAL(chosenByTheOther(), std::uint32_t{3});
}

void onlyTheChosenButtonChangesTheCamera() {
    using retricky::settings::Control;
    startRaceWithControllers();
    hold(0xFFFFFFFF); // None is chosen.
    hold(0);
    CHECK_EQUAL(chosen(), std::uint32_t{0});

    camera_presets::setChangeButton(Control::kY);
    hold(kCircle | kLeftStickClick | kRightStickClick | kAllOthers);
    hold(0);
    CHECK_EQUAL(chosen(), std::uint32_t{0});
    hold(kTriangle);
    CHECK_EQUAL(chosen(), std::uint32_t{1});
    choose(kCamera, 0);

    camera_presets::setChangeButton(Control::kLeftStickClick);
    hold(kTriangle | kCircle | kRightStickClick | kAllOthers);
    hold(0);
    CHECK_EQUAL(chosen(), std::uint32_t{0});
    hold(kLeftStickClick);
    CHECK_EQUAL(chosen(), std::uint32_t{1});

    camera_presets::setChangeButton(Control::kRightStickClick);
    hold(kCircle | kLeftStickClick | kAllOthers);
    hold(0);
    CHECK_EQUAL(chosen(), std::uint32_t{1});
    hold(kRightStickClick);
    CHECK_EQUAL(chosen(), std::uint32_t{2});
}

void aPressDoesNothingWhileTheGameDirectsTheCamera() {
    startRaceWithControllers();
    camera_presets::setChangeButton(retricky::settings::Control::kB);
    for (const std::uint32_t directed : {kCamera + 0x3C, std::uint32_t{0x001E26C6}}) {
        gameMemory->write8(directed, 1);
        hold(kCircle);
        hold(0);
        CHECK_EQUAL(chosen(), std::uint32_t{0});
        gameMemory->write8(directed, 0);
    }

    // A rider without a player has no buttons.
    gameMemory->write32(kRiders[0] + 0x86C, 0);
    hold(kCircle);
    CHECK_EQUAL(chosen(), std::uint32_t{0});
}

void writePresets() {
    std::filesystem::create_directories(folder());
    std::ofstream(folder() / "mine.toml")
        << "[preset]\nname = \"Mine\"\n"
           "[camera1]\nname = \"One\"\nstart_from = \"far\"\ndistance = 321\nangle = 80\n"
           "field_of_view = 90\n"
           "[camera2]\nname = \"Two\"\n[camera3]\nname = \"Three\"\n[camera4]\nname = \"Four\"\n"
           "[camera5]\nname = \"Five\"\ndistance = 500\n"
           "[camera6]\nname = \"Six\"\ndistance = 600\n";
    const std::filesystem::path mod =
        game() / "mods/ui/my-mod/camera"; // As from the Community page.
    std::filesystem::create_directories(mod);
    std::ofstream(mod / "single.toml")
        << "[preset]\nname = \"Single\"\n[camera1]\nname = \"Only\"\n";
    std::ofstream(folder() / "broken.toml") << "[preset]\nname = \"Broken\"\n";
}

} // namespace

extern "C" std::uint32_t retricky_call_guest_function(std::uint32_t address, const std::uint32_t*,
                                                      int) {
    if (address == 0x000CA120) {
        CHECK_EQUAL(registers.ecx, kPauses);
        return isPaused ? 0xFFFFFF01 : 0xFFFFFF00; // Only the lowest byte counts.
    }
    if (address == kPlaceMethod) {
        const RetrickyRegisters before = registers;
        place(before.ecx);
        registers = before;
        return 0;
    }
    CHECK_EQUAL(address, std::uint32_t{0x0007A6F0});
    CHECK(registers.ecx == kCamera || registers.ecx == kOtherCamera);
    ++timesShown;
    return 0;
}

int main() {
    GuestMemory memory;
    memory.commit(0x001E0000, 0x10000); // The game's own values.
    memory.commit(kStack, 0x8000);
    gameMemory = &memory;
    writePresets();
    RUN_TEST(withoutAPresetNothingChanges);
    RUN_TEST(anUnknownCameraIsNotFound);
    RUN_TEST(aPresetsNumbersTakeTheirPlace);
    RUN_TEST(aChangeCountsAtOnce);
    RUN_TEST(eachPlayerHasTheirOwnCamera);
    RUN_TEST(camerasTheGameLoadsAgainAreItsOwn);
    RUN_TEST(theOptionGoesThroughAllCameras);
    RUN_TEST(aCameraThatIsNotThereBecomesTheFirst);
    RUN_TEST(thePauseMenuShowsTheName);
    RUN_TEST(switchingBackAndForthKeepsEveryNumber);
    RUN_TEST(aNumberTheGameChangesDoesNotKeepThePreset);
    RUN_TEST(aChangeShowsWhilePaused);
    RUN_TEST(aChangeGoesToACameraThatIsThere);
    RUN_TEST(aChangeInTheMenusTouchesNoCamera);
    RUN_TEST(aPressGoesToTheNextCamera);
    RUN_TEST(eachPlayersButtonChangesTheirCamera);
    RUN_TEST(onlyTheChosenButtonChangesTheCamera);
    RUN_TEST(aPressDoesNothingWhileTheGameDirectsTheCamera);
    std::filesystem::remove_all(game());
    return simple_test::finish();
}
