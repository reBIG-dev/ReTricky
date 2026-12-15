// The game's Direct3D, supplied by ReTricky.
//
// The game was built with the Xbox version of Direct3D 8, which turns every
// call into commands for the Xbox graphics chip. A PC has no such chip, so
// ReTricky replaces the Direct3D functions the game calls (see
// docs/graphics/direct3d-replacement.md for the list and what each one does)
// and will draw through SDL3 instead.
//
// This file is the first step: it creates the device, shows the colour the game
// clears the screen to (game_window.h), and accepts every other call that would
// have sent commands to the chip, without drawing anything yet.
// Functions that only do bookkeeping in memory (creating buffers and shaders,
// setting deferred states) still run as translated from the game.

#include "game_call.h"
#include "game_window.h"

#include "retricky/core/log.h"

#include <cstdint>
#include <set>
#include <string>

namespace {

// Where the game's Direct3D keeps its device. See the documentation above.
constexpr std::uint32_t kDevice = 0x00174B30;
constexpr std::uint32_t kDevicePointer = 0x001776C0;

// The device's command buffer write pointer (offset 0) and its limit (offset 4).
constexpr std::uint32_t kCommandWritePointer = kDevice + 0;
constexpr std::uint32_t kCommandLimit = kDevice + 4;

// Functions not replaced yet may still write chip commands. They get a buffer
// that is emptied whenever it fills up, so their commands are simply dropped.
// The limit leaves room for the largest single write the game's Direct3D makes.
constexpr std::uint32_t kCommandBufferSize = 512 * 1024;
constexpr std::uint32_t kCommandBufferSpare = 64 * 1024;
std::uint32_t commandBuffer = 0;

// Resource header bits (the first word of every Direct3D resource).
constexpr std::uint32_t kResourceTypeSurface = 0x00050000;
constexpr std::uint32_t kResourceCreatedByDirect3D = 0x01000000;

std::uint32_t backBuffer = 0;

// Logs the first call of each function that does nothing yet.
void noteNotDrawnYet(const char* name) {
    static std::set<std::string> seen;
    if (seen.insert(name).second) {
        retricky::core::logInfo("direct3d", std::string(name) + " called (not drawn yet)");
    }
}

void ignoreCall(const char* name, std::uint32_t stackArgumentCount) {
    GameCall call;
    noteNotDrawnYet(name);
    call.finish(stackArgumentCount);
}

std::uint32_t createBackBuffer() {
    // A surface header: Common, Data, Lock, Format, Size, Parent. The reference
    // count (low 16 bits of Common) starts high so the game's own releases can
    // never free it.
    auto& memory = GameCall::memory();
    const std::uint32_t surface = retricky::kernel::allocateContiguousMemory(0x20);
    memory.write32(surface, kResourceCreatedByDirect3D | kResourceTypeSurface | 0x100);
    return surface;
}

} // namespace

extern "C" {

// Direct3D_CreateDevice(adapter, device type, window, behaviour flags,
// presentation parameters, where to store the device).
void replaced_Direct3D_CreateDevice(void) {
    GameCall call;
    auto& memory = GameCall::memory();

    if (commandBuffer == 0) {
        commandBuffer = retricky::kernel::allocateContiguousMemory(kCommandBufferSize);
        backBuffer = createBackBuffer();
    }
    memory.write32(kCommandWritePointer, commandBuffer);
    memory.write32(kCommandLimit, commandBuffer + kCommandBufferSize - kCommandBufferSpare);
    memory.write32(kDevicePointer, kDevice);

    const std::uint32_t parameters = call.argument(4);
    retricky::core::logInfo("direct3d", "Device created, " +
                                            std::to_string(memory.read32(parameters)) + " x " +
                                            std::to_string(memory.read32(parameters + 4)));

    const std::uint32_t deviceOut = call.argument(5);
    if (deviceOut != 0) {
        memory.write32(deviceOut, kDevice);
    }
    call.finish(6);
}

// Internal: makes room in the command buffer (fastcall, ecx = device) and
// returns the new write pointer. Commands written so far are dropped.
void replaced_MakeCommandBufferSpace(void) {
    GameCall call;
    GameCall::memory().write32(kCommandWritePointer, commandBuffer);
    call.finish(0, commandBuffer);
}

// GetBackBuffer(index, type, where to store the surface).
void replaced_GetBackBuffer(void) {
    GameCall call;
    auto& memory = GameCall::memory();
    memory.write32(backBuffer, memory.read32(backBuffer) + 1);
    memory.write32(call.argument(2), backBuffer);
    call.finish(3);
}

// Fastcall: (render state method, value).
void replaced_SetRenderState_Simple(void) {
    ignoreCall("SetRenderState (immediate)", 0);
}

void replaced_SetRenderState_CullMode(void) {
    ignoreCall("SetRenderState_CullMode", 1);
}
void replaced_SetRenderState_Unknown167300(void) {
    ignoreCall("SetRenderState at 0x00167300", 1);
}
void replaced_SetRenderState_FillMode(void) {
    ignoreCall("SetRenderState_FillMode", 1);
}
void replaced_SetRenderState_ZEnable(void) {
    ignoreCall("SetRenderState_ZEnable", 1);
}
void replaced_SetRenderState_StencilEnable(void) {
    ignoreCall("SetRenderState_StencilEnable", 1);
}
void replaced_SetRenderState_StencilFail(void) {
    ignoreCall("SetRenderState_StencilFail", 1);
}

// Present(source rectangle, destination rectangle, window, dirty region).
void replaced_Present(void) {
    GameCall call;
    game_window::present();
    call.finish(4);
}

// Clear(rectangle count, rectangles, flags, colour, depth, stencil). Only
// clearing the whole picture to a colour is shown for now.
void replaced_Clear(void) {
    GameCall call;
    constexpr std::uint32_t kClearColour = 0x000000F0; // Red, green, blue and alpha.
    if ((call.argument(2) & kClearColour) != 0) {
        game_window::clear(call.argument(3));
    }
    call.finish(6);
}
// SetGammaRamp(flags, ramp).
void replaced_SetGammaRamp(void) {
    ignoreCall("SetGammaRamp", 2);
}
// Reset(presentation parameters).
void replaced_Reset(void) {
    ignoreCall("Reset", 1);
}
// SetViewport(viewport).
void replaced_SetViewport(void) {
    ignoreCall("SetViewport", 1);
}
// SetTexture(stage, texture).
void replaced_SetTexture(void) {
    ignoreCall("SetTexture", 2);
}
void replaced_BeginVisibilityTest(void) {
    ignoreCall("BeginVisibilityTest", 0);
}
// EndVisibilityTest(index).
void replaced_EndVisibilityTest(void) {
    ignoreCall("EndVisibilityTest", 1);
}
// DrawVertices(primitive type, start vertex, vertex count).
void replaced_DrawVertices(void) {
    ignoreCall("DrawVertices", 3);
}
// DrawIndexedVertices(primitive type, vertex count, indices).
void replaced_DrawIndexedVertices(void) {
    ignoreCall("DrawIndexedVertices", 3);
}
// SetVertexData4f(register, x, y, z, w).
void replaced_SetVertexData4f(void) {
    ignoreCall("SetVertexData4f", 5);
}
// SetShaderConstantMode(mode).
void replaced_SetShaderConstantMode(void) {
    ignoreCall("SetShaderConstantMode", 1);
}
// SetVertexShader(handle).
void replaced_SetVertexShader(void) {
    ignoreCall("SetVertexShader", 1);
}
// SetVertexShaderConstant(register, data, count).
void replaced_SetVertexShaderConstant(void) {
    ignoreCall("SetVertexShaderConstant", 3);
}
void replaced_Unknown16A8F0(void) {
    ignoreCall("Direct3D function at 0x0016A8F0", 3);
}
// SetPixelShader(handle).
void replaced_SetPixelShader(void) {
    ignoreCall("SetPixelShader", 1);
}

// VertexBuffer Lock(buffer, offset, size, where to store the pointer, flags).
// The original first waits until the graphics chip has finished with the
// buffer; there is no chip, so the pointer is returned at once.
void replaced_VertexBuffer_Lock(void) {
    GameCall call;
    auto& memory = GameCall::memory();
    const std::uint32_t buffer = call.argument(0);
    const std::uint32_t data = memory.read32(buffer + 4) | 0x80000000u;
    memory.write32(call.argument(3), data + call.argument(1));
    call.finish(5);
}

} // extern "C"
