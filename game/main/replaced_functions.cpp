// Game functions ReTricky supplies itself instead of translating them.
//
// tools/lifter/lift.py lists them (REPLACED_FUNCTIONS) by their address in the
// game and the name used here. The translated code calls these wherever the
// game called the original, the same way it calls any translated function:
// the arguments and return address are on the game's stack, and the function
// returns its result in eax and removes what the original removed.
//
// Controllers
//   The Xbox libraries the game was built with include a USB driver that talks
//   to the Xbox's own USB chip. A PC has no such chip, so ReTricky replaces the
//   functions the game calls to find and read controllers, and answers them
//   from the PC's gamepads and keyboard (game_input.cpp). Memory units and
//   headsets are never plugged in.
//
// Draw distance
//   The game sets up its camera's view with Direct3D's
//   D3DXMatrixPerspectiveFovLH. ReTricky's version moves the far end of the
//   view further out when a longer draw distance is chosen, and widens or
//   narrows the view when another field of view is chosen.
//
// First person
//   The game has a view from the rider's eyes, used while a button is held
//   (sub_000783D0, called every frame for each player). ReTricky's version
//   can make it the usual view: then holding the button shows the view from
//   behind instead.
//
// Falling snow
//   ReTricky can make it snow every time or never instead of by the game's
//   small chance. It steps in at the function that sets the snow's wind, which
//   the game calls right after rolling for snow (see game_cheats.h).
//
// Display mode
//   The game can draw for a normal TV, letterboxed, or for a 16:9 TV, where it
//   squeezes a wider view into its 640 pixels for the TV to stretch back out.
//   ReTricky uses the same squeeze for any wide screen and stretches the 3D
//   scene back out itself (see game_window::sceneStretch).
//
// Cinematic bars
//   While the game shows the course before a race, black bars close in above
//   and below the picture. The game shrinks the picture to fit between them,
//   which squashes it. ReTricky lets the bars cover the picture instead, or
//   leaves them out.

#include "camera_presets.h"
#include "game_call.h"
#include "game_cheats.h"
#include "game_input.h"
#include "game_window.h"
#include "screen_shape.h"

#include "retricky/core/log.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace {

// The game's description of a controller (XDEVICE_TYPE_GAMEPAD). Every
// device-type argument is the address of one of these; the others are memory
// units and headsets.
constexpr std::uint32_t kGamepadDeviceType = 0x0017FB40;

constexpr std::uint32_t kSuccess = 0;
constexpr std::uint32_t kDeviceNotConnected = 1167; // ERROR_DEVICE_NOT_CONNECTED
constexpr std::uint32_t kAllPorts = (1u << game_input::kPorts) - 1;

// Handles given to the game for open controllers: the port number plus one,
// so that no handle is 0.
std::uint32_t handleForPort(std::uint32_t port) {
    return port + 1;
}

// Finds the port of a handle; false if the handle is not one of ours.
bool findPort(std::uint32_t handle, std::uint32_t& port) {
    if (handle < 1 || handle > game_input::kPorts) {
        return false;
    }
    port = handle - 1;
    return true;
}

// The ports with a controller plugged in, one bit per port.
std::uint32_t pluggedInPorts(std::uint32_t deviceType) {
    if (deviceType != kGamepadDeviceType) {
        return 0;
    }
    std::uint32_t ports = 0;
    for (std::uint32_t port = 0; port < game_input::kPorts; ++port) {
        if (game_input::readPad(port).pluggedIn) {
            ports |= 1u << port;
        }
    }
    return ports;
}

// The ports the game was last told have a controller, for
// XGetDeviceChanges. Only used by the game thread that holds the CPU.
std::uint32_t reportedGamepads = 0;

// Whether the view from the rider's eyes is showing, as last seen by
// replaced_EyesView, and when. The game asks about the view every frame of a
// race, so a value older than kEyesViewForgottenAfter is out of date (the
// race is over).
bool eyesViewShowing = false;
std::chrono::steady_clock::time_point eyesViewSeenAt{};
constexpr std::chrono::milliseconds kEyesViewForgottenAfter{250};

bool showingEyesView() {
    return eyesViewShowing &&
           std::chrono::steady_clock::now() - eyesViewSeenAt < kEyesViewForgottenAfter;
}

// The game's view from the rider's eyes is wide (about 70 degrees from top
// to bottom). On a 4:3 TV that is 86 degrees across, but the game keeps the
// height of its view on wider screens, so at 32:9 it would be 136 degrees
// across and look like a fisheye. So in that view, no more is shown across
// than on a 16:9 screen (about 102 degrees); wider screens show less from
// top to bottom instead. Other views are left as the game asks.
float viewForTheScreen(float fieldOfView, float aspect) {
    if (!showingEyesView()) {
        return fieldOfView;
    }

    constexpr float kWidestAcrossShape = 16.0f / 9.0f;
    const float widestAcross = std::tan(fieldOfView / 2) * kWidestAcrossShape;
    const float across = std::tan(fieldOfView / 2) * aspect;
    if (across <= widestAcross) {
        return fieldOfView;
    }

    return 2 * std::atan(widestAcross / aspect);
}

// How much of the screen's height is between the cinematic bars; 1 without
// bars. Only used by the game thread that holds the CPU.
float heightBetweenBars = 1.0f;

// See screen_shape.h. The same.
bool cinematicBars = false;

// The game's renderer, once it has set its display mode. The same.
std::uint32_t gameRenderer = 0;

// The part of a view that is still seen between the cinematic bars. A smaller
// view in a picture that is as much smaller keeps everything the same size, so
// the bars seem to cover the picture.
float viewBetweenBars(float fieldOfView) {
    return 2 * std::atan(std::tan(fieldOfView / 2) * heightBetweenBars);
}

// What the game's renderer keeps about the display, from kDisplaySettings on.
struct DisplaySettings {
    std::uint32_t mode = 0;  // See replaced_SetDisplayMode.
    float barHeight = 0.0f;  // The black bar at the top, as a part of the screen's height.
    float height = 1.0f;     // The picture between the bars, likewise.
    float pixelWidth = 1.0f; // How wide a pixel is compared with a 4:3 TV's.
    float viewHeight = 1.0f; // 1 keeps the view's height (see sub_000FE770).
};
constexpr std::uint32_t kDisplaySettings = 0x530;

void storeDisplaySettings(std::uint32_t renderer, const DisplaySettings& settings) {
    auto& memory = GameCall::memory();
    const std::uint32_t address = renderer + kDisplaySettings;
    memory.write32(address, settings.mode);
    memory.write32(address + 4, std::bit_cast<std::uint32_t>(settings.barHeight));
    memory.write32(address + 8, std::bit_cast<std::uint32_t>(settings.height));
    memory.write32(address + 12, std::bit_cast<std::uint32_t>(settings.pixelWidth));
    memory.write32(address + 16, std::bit_cast<std::uint32_t>(settings.viewHeight));
    heightBetweenBars = settings.height;
    gameRenderer = renderer;
}

// On a wide screen the pixels are as many times narrower as the picture is
// wider than the game's own.
float pixelWidthOnThisScreen() {
    return 1.0f / game_window::sceneStretch();
}

} // namespace

bool hasCinematicBars() {
    return cinematicBars;
}

void keepScreenShape() {
    if (gameRenderer == 0) {
        return;
    }
    auto& memory = GameCall::memory();
    constexpr std::uint32_t kPixelWidth = kDisplaySettings + 12;
    constexpr std::uint32_t kTvMode = 2; // Has a pixel width of its own.
    const auto pixelWidth = std::bit_cast<std::uint32_t>(pixelWidthOnThisScreen());
    if (memory.read32(gameRenderer + kDisplaySettings) != kTvMode &&
        memory.read32(gameRenderer + kPixelWidth) != pixelWidth) {
        memory.write32(gameRenderer + kPixelWidth, pixelWidth);
    }
}

extern "C" {

// XInitDevices(number of device types, list of device types): the game says
// which kinds of devices it uses, and the original then starts the USB host
// controller and the drivers for pads, memory units and headsets. Nothing to
// start on a PC; the game's device lists stay empty until ReTricky fills them.
void replaced_XInitDevices(void) {
    GameCall call;
    retricky::core::logInfo("controllers", "The game asked for " +
                                               std::to_string(call.argument(0)) +
                                               " kinds of device");
    call.finish(2);
}

// XGetDevices(device type): which ports have a device of this type plugged
// in, one bit per port.
void replaced_XGetDevices(void) {
    GameCall call;
    const std::uint32_t deviceType = call.argument(0);
    const std::uint32_t ports = pluggedInPorts(deviceType);
    if (deviceType == kGamepadDeviceType) {
        reportedGamepads = ports;
    }
    call.finish(1, ports);
}

// XGetDeviceChanges(device type, where to store the ports plugged in, where to
// store the ports removed) since the game last asked. Returns whether
// anything changed.
void replaced_XGetDeviceChanges(void) {
    GameCall call;
    auto& memory = GameCall::memory();

    std::uint32_t pluggedIn = 0;
    std::uint32_t removed = 0;
    if (call.argument(0) == kGamepadDeviceType) {
        const std::uint32_t now = pluggedInPorts(kGamepadDeviceType);
        pluggedIn = now & ~reportedGamepads & kAllPorts;
        removed = reportedGamepads & ~now & kAllPorts;
        reportedGamepads = now;
    }

    memory.write32(call.argument(1), pluggedIn);
    memory.write32(call.argument(2), removed);
    call.finish(3, (pluggedIn | removed) != 0 ? 1 : 0);
}

// XInputOpen(device type, port, slot, polling parameters): returns a handle
// for reading the controller, or 0 if none is there.
void replaced_XInputOpen(void) {
    GameCall call;
    const std::uint32_t deviceType = call.argument(0);
    const std::uint32_t port = call.argument(1);
    const bool there = port < game_input::kPorts && (pluggedInPorts(deviceType) >> port) & 1;
    if (there) {
        retricky::core::logInfo("controllers", "The game opened the controller in port " +
                                                   std::to_string(port + 1));
    }
    call.finish(4, there ? handleForPort(port) : 0);
}

// XInputClose(handle).
void replaced_XInputClose(void) {
    GameCall call;
    call.finish(1);
}

// XInputGetCapabilities(handle, capabilities): a standard controller with
// both rumble motors.
void replaced_XInputGetCapabilities(void) {
    GameCall call;
    auto& memory = GameCall::memory();
    const std::uint32_t capabilities = call.argument(1);

    std::uint32_t port = 0;
    if (!findPort(call.argument(0), port)) {
        call.finish(2, kDeviceNotConnected);
        return;
    }

    // XINPUT_CAPABILITIES: sub-type (1 byte), reserved (2), the controls the
    // controller has (an XINPUT_GAMEPAD, 18 bytes) and the motors (2 x 2).
    constexpr std::uint32_t kSize = 25;
    constexpr std::uint32_t kGamepadSubType = 1;
    constexpr std::uint32_t kMotors = 21;

    for (std::uint32_t offset = 0; offset < kSize; ++offset) {
        memory.write8(capabilities + offset, 0);
    }

    memory.write8(capabilities, kGamepadSubType);
    memory.write16(capabilities + kMotors, 0xFFFF);
    memory.write16(capabilities + kMotors + 2, 0xFFFF);
    call.finish(2, kSuccess);
}

// XInputGetState(handle, state): the controller's buttons and sticks.
void replaced_XInputGetState(void) {
    GameCall call;
    auto& memory = GameCall::memory();
    std::uint32_t port = 0;
    const std::uint32_t state = call.argument(1);

    if (!findPort(call.argument(0), port) || !game_input::readPad(port).pluggedIn) {
        call.finish(2, kDeviceNotConnected);
        return;
    }

    const game_input::Pad pad = game_input::readPad(port);

    // XINPUT_STATE: a packet number that changes with the state, then an
    // XINPUT_GAMEPAD: buttons, 8 pressure-sensitive buttons, and the sticks.
    memory.write32(state, game_input::changeCount(port));
    memory.write16(state + 4, pad.buttons);
    for (std::uint32_t button = 0; button < pad.analogButtons.size(); ++button) {
        memory.write8(state + 6 + button, pad.analogButtons[button]);
    }

    memory.write16(state + 14, static_cast<std::uint16_t>(pad.leftStickX));
    memory.write16(state + 16, static_cast<std::uint16_t>(pad.leftStickY));
    memory.write16(state + 18, static_cast<std::uint16_t>(pad.rightStickX));
    memory.write16(state + 20, static_cast<std::uint16_t>(pad.rightStickY));
    call.finish(2, kSuccess);
}

// XInputSetState(handle, feedback): starts the rumble motors. The feedback
// starts with a status the game watches, which the Xbox set once the request
// was done; here it is done at once. The motor speeds follow a 66-byte header.
void replaced_XInputSetState(void) {
    GameCall call;
    auto& memory = GameCall::memory();
    std::uint32_t port = 0;
    const std::uint32_t feedback = call.argument(1);

    if (!findPort(call.argument(0), port)) {
        call.finish(2, kDeviceNotConnected);
        return;
    }

    constexpr std::uint32_t kMotors = 66;
    game_input::setRumble(port, memory.read16(feedback + kMotors),
                          memory.read16(feedback + kMotors + 2));
    memory.write32(feedback, kSuccess);
    call.finish(2, kSuccess);
}

// The renderer's SetDisplayMode(mode), a method (ecx: the renderer). Mode 0 is
// a normal 4:3 TV, 1 letterboxed (the 3D scene in a band 3/4 of the height,
// starting 1/8 down) and 2 a 16:9 TV. The renderer keeps the mode at +0x530,
// the band's top and height at +0x534 and +0x538, and at +0x53C how much
// narrower a pixel is than on a 4:3 TV. Both ways the game sets up its camera
// divide the screen's shape by that, so a smaller number gives a wider view,
// and the culling follows it. The game asks for mode 0 here.
void replaced_SetDisplayMode(void) {
    GameCall call;
    const std::uint32_t renderer = call.ecx();
    DisplaySettings settings;
    settings.mode = call.argument(0);
    cinematicBars = settings.mode == 1;

    if (settings.mode <= 2) {
        if (settings.mode == 1 && game_window::cinematicBarsShown()) {
            settings.barHeight = 0.125f;
            settings.height = 0.75f;
        }

        settings.pixelWidth = settings.mode == 2 ? 0.75f : pixelWidthOnThisScreen();
        storeDisplaySettings(renderer, settings);
    } else {
        GameCall::memory().write32(renderer + kDisplaySettings, settings.mode);
    }

    call.finish(1);
}

// The renderer's SetDisplaySettings(settings), a method (ecx: the renderer):
// sets the numbers SetDisplayMode sets, each as the game likes. The game calls
// it for every step of the cinematic bars. As they close it also lowers the
// pixel width and the view's height from 1 to 0.75, which squashes the
// picture and undoes the shape of a wide screen, so ReTricky keeps its own
// (see viewBetweenBars).
void replaced_SetDisplaySettings(void) {
    GameCall call;
    auto& memory = GameCall::memory();
    const std::uint32_t asked = call.argument(0);
    DisplaySettings settings;
    settings.mode = memory.read32(asked);
    settings.pixelWidth = pixelWidthOnThisScreen();
    cinematicBars = std::bit_cast<float>(memory.read32(asked + 4)) > 0;

    if (game_window::cinematicBarsShown()) {
        settings.barHeight = std::bit_cast<float>(memory.read32(asked + 4));
        settings.height = std::bit_cast<float>(memory.read32(asked + 8));
    }

    storeDisplaySettings(call.ecx(), settings);
    call.finish(1);
}

// sub_000783D0(bool held), a method of a player's race camera: while held,
// the camera uses its view from the rider's eyes (mode 3), remembering the
// mode it had; when let go, it goes back to that mode. With first person
// chosen, holding swaps the other way. Nothing changes during replays.
void replaced_EyesView(void) {
    GameCall call;
    auto& memory = GameCall::memory();
    const std::uint32_t camera = call.ecx();
    const bool held = (call.argument(0) & 0xFF) != 0;
    const bool eyes = held != game_window::firstPerson();

    // The game's only call of this, for each player in a race, has the rider in esi.
    RetrickyRegisters registers{};
    retricky_read_registers(&registers);
    camera_presets::changeOnPress(camera, registers.esi);
    camera_presets::checkCamera(camera);

    // While either byte is set the game leaves the view alone (replays and
    // shots the game directs, as far as is known).
    constexpr std::uint32_t kLeftAlone = 0x3C;
    constexpr std::uint32_t kAllLeftAlone = 0x001E26C6;
    constexpr std::uint32_t kMode = 0x428;
    constexpr std::uint32_t kModeBefore = 0x20;
    constexpr std::uint32_t kMoving = 0x28;  // Cleared when the view changes.
    constexpr std::uint32_t kChanged = 0x14; // Two bytes: the view changed.
    constexpr std::uint32_t kEyesMode = 3;
    auto markChanged = [&] {
        memory.write8(camera + kChanged, 1);
        memory.write8(camera + kChanged + 1, 1);
    };

    if (memory.read8(camera + kLeftAlone) == 0 && memory.read8(kAllLeftAlone) == 0) {
        const std::uint32_t mode = memory.read32(camera + kMode);
        if (eyes && mode != kEyesMode) {
            memory.write32(camera + kMoving, 0);
            memory.write32(camera + kModeBefore, mode);
            markChanged();
            memory.write32(camera + kMode, kEyesMode);
        } else if (!eyes && mode == kEyesMode) {
            const std::uint32_t before = memory.read32(camera + kModeBefore);
            memory.write32(camera + kMode, before);

            if (before != mode) {
                markChanged();
            }
        }
    }

    eyesViewShowing = memory.read32(camera + kMode) == kEyesMode;
    eyesViewSeenAt = std::chrono::steady_clock::now();
    call.finish(1);
}

// sub_000DE8B0(wind), a method of the falling snow: keeps the wind, four
// numbers. The game calls it once for each course, while it sets up the race
// and just after it rolled for snow; esi then holds the race object.
void replaced_SetSnowfallWind(void) {
    GameCall call;
    auto& memory = GameCall::memory();
    constexpr std::uint32_t kWind = 0x4A0;
    const std::uint32_t snowfall = call.ecx();
    const std::uint32_t wind = call.argument(0);
    for (std::uint32_t i = 0; i < 4; ++i) {
        memory.write32(snowfall + kWind + 4 * i, memory.read32(wind + 4 * i));
    }

    RetrickyRegisters registers{};
    retricky_read_registers(&registers);
    game_cheats::applySnowfall(registers.esi);
    call.finish(1);
}

// D3DXMatrixPerspectiveFovLH(matrix out, field of view, aspect, near, far):
// the camera's projection, as D3DX worked it out (a left-handed view, depth
// 0 at near to 1 at far). Anything further than "far" is cut off, so the far
// distance is multiplied by game_window::drawDistance(), and the field of
// view (from top to bottom, in radians) by game_window::fieldOfView().
// Returns the matrix.
void replaced_PerspectiveFov(void) {
    GameCall call;
    auto& memory = GameCall::memory();
    const std::uint32_t matrix = call.argument(0);
    auto floatArgument = [&](std::uint32_t index) {
        return std::bit_cast<float>(call.argument(index));
    };

    const float gameFieldOfView = floatArgument(1);
    const float aspect = floatArgument(2);
    const float nearDistance = floatArgument(3);
    const float gameFarDistance = floatArgument(4);
    const float farDistance = gameFarDistance * game_window::drawDistance();

    // Wider or narrower than the game's own view, short of a half turn.
    constexpr float kWidestView = 3.0f; // About 172 degrees.
    const float wholeView = std::min(
        viewForTheScreen(gameFieldOfView, aspect) * game_window::fieldOfView(), kWidestView);
    const float fieldOfView = viewBetweenBars(wholeView);

    // Logs the first few different far distances, to see what the game uses.
    static float lastLogged = 0.0f;
    static int logged = 0;
    constexpr int kMostLogged = 20;
    if (gameFarDistance != lastLogged && logged < kMostLogged) {
        lastLogged = gameFarDistance;
        ++logged;
        char line[160];
        std::snprintf(line, sizeof(line),
                      "Camera: near %.2f, far %.1f (drawn to %.1f), field of view %.3f (drawn "
                      "with %.3f)",
                      nearDistance, gameFarDistance, farDistance, gameFieldOfView, fieldOfView);
        retricky::core::logInfo("display", line);
    }

    const float yScale = std::cos(fieldOfView / 2) / std::sin(fieldOfView / 2);
    const float depthScale = farDistance / (farDistance - nearDistance);
    // Row by row, as D3DX lays out a matrix.
    const float rows[4][4] = {{yScale / aspect, 0, 0, 0},
                              {0, yScale, 0, 0},
                              {0, 0, depthScale, 1},
                              {0, 0, -depthScale * nearDistance, 0}};
    for (std::uint32_t row = 0; row < 4; ++row) {
        for (std::uint32_t column = 0; column < 4; ++column) {
            memory.write32(matrix + (row * 4 + column) * 4,
                           std::bit_cast<std::uint32_t>(rows[row][column]));
        }
    }
    call.finish(5, matrix);
}

} // extern "C"
