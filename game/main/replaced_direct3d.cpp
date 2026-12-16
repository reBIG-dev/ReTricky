// The game's Direct3D, supplied by ReTricky.
//
// The game was built with the Xbox version of Direct3D 8, which turns every
// call into commands for the Xbox graphics chip. A PC has no such chip, so
// ReTricky replaces the Direct3D functions the game calls (see
// docs/graphics/direct3d-replacement.md for the list and what each one does)
// and will draw through SDL3 instead.
//
// So far it creates the device, records the textures and shaders the game sets,
// and draws the game's 2D screen-space triangles (menus and text) into the
// window (game_window.h). Other calls that would have sent commands to the
// chip are accepted without effect for now.
// Functions that only do bookkeeping in memory (creating buffers and shaders,
// setting deferred states) still run as translated from the game.

#include "game_call.h"
#include "game_window.h"
#include "xbox_texture.h"

#include "retricky/core/log.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <tuple>
#include <vector>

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

// The back buffer: the picture the game is drawing. Most of the game draws
// with triangles, but the video player writes its pixels straight into it.
constexpr std::uint32_t kScreenWidth = 640;
constexpr std::uint32_t kScreenHeight = 480;
constexpr std::uint32_t kBackBufferPitch = kScreenWidth * 4; // Bytes per row.
std::uint32_t backBuffer = 0;                                // Its header.
std::uint32_t backBufferPixels = 0;                          // Guest address of its pixels.
bool backBufferWritten = false; // Locked by the game since the last Present.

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

// What the game has set for drawing, as far as ReTricky records it so far.
constexpr std::uint32_t kTextureStages = 4;
struct DrawingState {
    std::uint32_t textures[kTextureStages] = {};
    std::uint32_t vertexShader = 0;
    std::uint32_t pixelShader = 0;
};
DrawingState state;

// Vertex stream 0, as the game's own SetStreamSource stores it.
constexpr std::uint32_t kStream0Buffer = 0x00174900;
constexpr std::uint32_t kStream0Stride = 0x001748F8;

std::string hex(std::uint32_t value) {
    char text[16];
    std::snprintf(text, sizeof(text), "%08X", value);
    return text;
}

// Counts frames, so each texture's contents are checked at most once a frame.
std::uint64_t presentCount = 0;

// With --verbose, logs each new kind of draw the game makes (by vertex size,
// shaders and texture format), to work out how to draw them.
void describeDraw(const char* name, std::uint32_t primitive, std::uint32_t startVertex,
                  std::uint32_t vertexCount, std::uint32_t indices) {
    auto& memory = GameCall::memory();
    const std::uint32_t textureFormat =
        state.textures[0] != 0 && memory.isRangeCommitted(state.textures[0], 20)
            ? memory.read32(state.textures[0] + 12)
            : 0;
    static std::set<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t>> seen;
    const auto kind = std::make_tuple(memory.read32(kStream0Stride), state.vertexShader,
                                      state.pixelShader, textureFormat);
    if (!seen.insert(kind).second) {
        return;
    }

    std::string text = std::string(name) + " primitive " + std::to_string(primitive) + ", start " +
                       std::to_string(startVertex) + ", count " + std::to_string(vertexCount) +
                       ", indices " + hex(indices) + ", vertex shader " + hex(state.vertexShader) +
                       ", pixel shader " + hex(state.pixelShader);

    const std::uint32_t buffer = memory.read32(kStream0Buffer);
    const std::uint32_t stride = memory.read32(kStream0Stride);
    text += ", stream 0 buffer " + hex(buffer) + " stride " + std::to_string(stride);
    if (buffer != 0 && stride != 0 && stride <= 64) {
        const std::uint32_t data = (memory.read32(buffer + 4) | 0x80000000u) + startVertex * stride;
        if (memory.isRangeCommitted(data, stride)) {
            text += ", first vertex";
            for (std::uint32_t offset = 0; offset < stride; offset += 4) {
                text += " " + hex(memory.read32(data + offset));
            }
        }
    }

    // A texture header: Common, Data, Lock, Format, Size.
    const std::uint32_t texture = state.textures[0];
    text += ", texture 0 " + hex(texture);
    if (texture != 0 && memory.isRangeCommitted(texture, 20)) {
        text += " (common " + hex(memory.read32(texture)) + " data " +
                hex(memory.read32(texture + 4)) + " format " + hex(memory.read32(texture + 12)) +
                " size " + hex(memory.read32(texture + 16)) + ")";
    }
    retricky::core::logDebug("direct3d", "Frame " + std::to_string(presentCount) + ": " + text);
}

// ---- Drawing 2D triangles ----
//
// The game's menus and text use vertices already in screen coordinates, 32
// bytes each: x, y, z, 1/w (always 1.0), colour, u, v and one unused word.
// Until the game's vertex shaders are understood, only draws that look like
// this are shown.

constexpr std::uint32_t kScreenVertexStride = 32;
constexpr std::uint32_t kFloatOne = 0x3F800000;

// Xbox primitive types.
enum Primitive : std::uint32_t {
    kTriangleList = 5,
    kTriangleStrip = 6,
    kTriangleFan = 7,
    kQuadList = 8,
    kQuadStrip = 9,
    kPolygon = 10,
};

struct CachedTexture {
    std::uint64_t contentHash = 0;
    std::uint64_t checkedAt = 0;
    std::shared_ptr<const game_window::TextureImage> image;
};
std::map<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>, CachedTexture> textureCache;

std::uint64_t hashBytes(std::span<const std::uint8_t> bytes) {
    std::uint64_t hash = 0xCBF29CE484222325ull; // FNV-1a.
    for (std::uint8_t byte : bytes) {
        hash = (hash ^ byte) * 0x100000001B3ull;
    }
    return hash;
}

// The decoded image of a texture header, or null if it cannot be decoded yet.
std::shared_ptr<const game_window::TextureImage> textureImage(std::uint32_t texture,
                                                              xbox_texture::Description& found) {
    auto& memory = GameCall::memory();
    if (texture == 0 || !memory.isRangeCommitted(texture, 20)) {
        return nullptr;
    }
    const std::uint32_t data = memory.read32(texture + 4) | 0x80000000u;
    const std::uint32_t format = memory.read32(texture + 12);
    const std::uint32_t size = memory.read32(texture + 16);
    if (!xbox_texture::describe(format, size, found)) {
        static std::set<std::uint32_t> reported;
        if (reported.insert(found.colourFormat).second) {
            retricky::core::logInfo("direct3d", "Texture format " + hex(found.colourFormat) +
                                                    " is not decoded yet");
        }
        return nullptr;
    }
    const std::uint32_t bytes = found.dataSize();
    if (!memory.isRangeCommitted(data, bytes)) {
        return nullptr;
    }

    CachedTexture& cached = textureCache[{data, format, size}];
    if (cached.image && cached.checkedAt == presentCount) {
        return cached.image;
    }
    const std::span<const std::uint8_t> content(
        reinterpret_cast<const std::uint8_t*>(memory.hostPointer(data)), bytes);
    const std::uint64_t hash = hashBytes(content);
    if (!cached.image || hash != cached.contentHash) {
        auto image = std::make_shared<game_window::TextureImage>();
        image->width = found.width;
        image->height = found.height;
        image->pixels = xbox_texture::decode(found, content);
        cached.image = std::move(image);
        cached.contentHash = hash;
    }
    cached.checkedAt = presentCount;
    return cached.image;
}

float readFloat(std::uint32_t address) {
    const std::uint32_t bits = GameCall::memory().read32(address);
    float value = 0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// Turns the vertex numbers of one draw into a list of triangles.
std::vector<std::uint32_t> triangleOrder(std::uint32_t primitive, std::uint32_t count) {
    std::vector<std::uint32_t> order;
    auto add = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
        order.insert(order.end(), {a, b, c});
    };
    switch (primitive) {
    case kTriangleList:
        for (std::uint32_t i = 0; i + 2 < count; i += 3) {
            add(i, i + 1, i + 2);
        }
        break;
    case kTriangleStrip:
        for (std::uint32_t i = 0; i + 2 < count; ++i) {
            if (i % 2 == 0) {
                add(i, i + 1, i + 2);
            } else {
                add(i + 1, i, i + 2);
            }
        }
        break;
    case kTriangleFan:
    case kPolygon:
        for (std::uint32_t i = 1; i + 1 < count; ++i) {
            add(0, i, i + 1);
        }
        break;
    case kQuadList:
        for (std::uint32_t i = 0; i + 3 < count; i += 4) {
            add(i, i + 1, i + 2);
            add(i, i + 2, i + 3);
        }
        break;
    case kQuadStrip:
        for (std::uint32_t i = 0; i + 3 < count; i += 2) {
            add(i, i + 1, i + 3);
            add(i, i + 3, i + 2);
        }
        break;
    default:
        break;
    }
    return order;
}

// Draws vertices from stream 0 if they are screen-space vertices. vertexAt
// maps a position in the draw to a vertex number in the stream.
template <typename VertexNumber>
void drawScreenVertices(std::uint32_t primitive, std::uint32_t count, VertexNumber vertexAt) {
    auto& memory = GameCall::memory();
    const std::uint32_t buffer = memory.read32(kStream0Buffer);
    const std::uint32_t stride = memory.read32(kStream0Stride);
    if (buffer == 0 || stride != kScreenVertexStride || count == 0) {
        return;
    }
    const std::uint32_t base = memory.read32(buffer + 4) | 0x80000000u;
    if (!memory.isCommitted(base) || memory.read32(base + vertexAt(0) * stride + 12) != kFloatOne) {
        return; // Not screen-space vertices.
    }

    xbox_texture::Description description;
    std::shared_ptr<const game_window::TextureImage> image =
        textureImage(state.textures[0], description);
    // Linear textures are addressed in texels rather than 0 to 1.
    const float uScale =
        (image && !description.swizzled) ? 1.0f / static_cast<float>(description.width) : 1.0f;
    const float vScale =
        (image && !description.swizzled) ? 1.0f / static_cast<float>(description.height) : 1.0f;

    std::vector<game_window::Vertex> triangles;
    for (std::uint32_t index : triangleOrder(primitive, count)) {
        const std::uint32_t address = base + vertexAt(index) * stride;
        if (!memory.isRangeCommitted(address, stride)) {
            return;
        }
        game_window::Vertex vertex;
        vertex.x = readFloat(address);
        vertex.y = readFloat(address + 4);
        vertex.colour = memory.read32(address + 16);
        vertex.u = readFloat(address + 20) * uScale;
        vertex.v = readFloat(address + 24) * vScale;
        triangles.push_back(vertex);
    }
    game_window::drawTriangles(std::move(image), std::move(triangles));
}

void createBackBuffer() {
    // A surface header: Common, Data, Lock, Format, Size, Parent. The reference
    // count (low 16 bits of Common) starts high so the game's own releases can
    // never free it.
    auto& memory = GameCall::memory();
    backBuffer = retricky::kernel::allocateContiguousMemory(0x20);
    backBufferPixels = retricky::kernel::allocateContiguousMemory(kBackBufferPitch * kScreenHeight);
    memory.write32(backBuffer, kResourceCreatedByDirect3D | kResourceTypeSurface | 0x100);

    // Data holds the physical address, as in every Direct3D resource.
    memory.write32(backBuffer + 4, backBufferPixels & 0x7FFFFFFFu);

    // Format: a two-dimensional linear X8R8G8B8 surface. Size: width - 1,
    // height - 1 and pitch / 64 - 1 (see xbox_texture.cpp).
    constexpr std::uint32_t kTwoDimensional = 0x20;
    constexpr std::uint32_t kMemoryChannel = 0x09;
    constexpr std::uint32_t kLinearX8R8G8B8 = 0x1E;
    memory.write32(backBuffer + 12, (kLinearX8R8G8B8 << 8) | kTwoDimensional | kMemoryChannel);
    memory.write32(backBuffer + 16, (kScreenWidth - 1) | ((kScreenHeight - 1) << 12) |
                                        ((kBackBufferPitch / 64 - 1) << 24));
}

// Shows what the game wrote into the back buffer, as a picture covering the
// whole screen.
void drawBackBuffer() {
    xbox_texture::Description description;
    std::shared_ptr<const game_window::TextureImage> image = textureImage(backBuffer, description);
    if (image) {
        game_window::drawFullScreen(std::move(image));
    }
}

// Logs how many frames the game showed, every 10 seconds, so a log shows
// whether the game is still running and how fast.
void logFrameRate() {
    using Clock = std::chrono::steady_clock;
    constexpr auto kInterval = std::chrono::seconds(10);
    static Clock::time_point intervalStart = Clock::now();
    static std::uint64_t framesAtStart = 0;
    const Clock::time_point now = Clock::now();
    if (now - intervalStart < kInterval) {
        return;
    }
    const double seconds = std::chrono::duration<double>(now - intervalStart).count();
    const double framesPerSecond = static_cast<double>(presentCount - framesAtStart) / seconds;
    retricky::core::logInfo("direct3d", "Frame " + std::to_string(presentCount) + ", " +
                                            std::to_string(static_cast<int>(framesPerSecond)) +
                                            " frames a second");
    intervalStart = now;
    framesAtStart = presentCount;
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
        createBackBuffer();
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

// Surface_LockRect(surface, where to store the locked rectangle, rectangle,
// flags). The game only locks the back buffer, to write video frames into it.
// The locked rectangle is the pitch in bytes, then the address of the first pixel.
void replaced_Surface_LockRect(void) {
    GameCall call;
    auto& memory = GameCall::memory();
    const std::uint32_t surface = call.argument(0);
    const std::uint32_t lockedRectangle = call.argument(1);
    const std::uint32_t rectangle = call.argument(2);
    if (surface != backBuffer) {
        noteNotDrawnYet("Surface_LockRect on a surface other than the back buffer");
        memory.write32(lockedRectangle, 0);
        memory.write32(lockedRectangle + 4, 0);
        call.finish(4);
        return;
    }
    std::uint32_t first = backBufferPixels;
    if (rectangle != 0) {
        // A rectangle is left, top, right, bottom.
        first += memory.read32(rectangle + 4) * kBackBufferPitch + memory.read32(rectangle) * 4;
    }
    memory.write32(lockedRectangle, kBackBufferPitch);
    memory.write32(lockedRectangle + 4, first);
    backBufferWritten = true;
    call.finish(4);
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
    if (backBufferWritten) {
        drawBackBuffer();
        backBufferWritten = false;
    }
    logFrameRate();
    {
        // Waiting for the window takes up to a frame; loading and sound go on meanwhile.
        retricky::kernel::OtherGameThreadsMayRun meanwhile;
        game_window::present();
    }
    ++presentCount;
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
    GameCall call;
    noteNotDrawnYet("SetTexture");
    const std::uint32_t stage = call.argument(0);
    if (stage < kTextureStages) {
        state.textures[stage] = call.argument(1);
    }
    call.finish(2);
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
    GameCall call;
    noteNotDrawnYet("DrawVertices");
    const std::uint32_t start = call.argument(1);
    describeDraw("DrawVertices", call.argument(0), start, call.argument(2), 0);
    drawScreenVertices(call.argument(0), call.argument(2),
                       [start](std::uint32_t index) { return start + index; });
    call.finish(3);
}
// DrawIndexedVertices(primitive type, vertex count, indices).
void replaced_DrawIndexedVertices(void) {
    GameCall call;
    noteNotDrawnYet("DrawIndexedVertices");
    const std::uint32_t indices = call.argument(2);
    describeDraw("DrawIndexedVertices", call.argument(0), 0, call.argument(1), indices);
    drawScreenVertices(call.argument(0), call.argument(1), [indices](std::uint32_t index) {
        return static_cast<std::uint32_t>(GameCall::memory().read16(indices + 2 * index));
    });
    call.finish(3);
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
    GameCall call;
    noteNotDrawnYet("SetVertexShader");
    state.vertexShader = call.argument(0);
    call.finish(1);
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
    GameCall call;
    noteNotDrawnYet("SetPixelShader");
    state.pixelShader = call.argument(0);
    call.finish(1);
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
