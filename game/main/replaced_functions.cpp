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

#include "game_call.h"
#include "game_input.h"

#include "retricky/core/log.h"

#include <cstdint>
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

} // namespace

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

} // extern "C"
