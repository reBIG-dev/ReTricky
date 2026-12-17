// The game's Direct3D, supplied by ReTricky.
//
// The game was built with the Xbox version of Direct3D 8, which turns every
// call into commands for the Xbox graphics chip. A PC has no such chip, so
// ReTricky replaces the Direct3D functions the game calls (see
// docs/graphics/direct3d-replacement.md for the list and what each one does)
// and draws through SDL3 instead.
//
// It creates the device, records the textures, shaders and render states the
// game sets, and draws into the window (game_window.h): 2D screen-space
// triangles (menus and text) as they are, and 3D through the game's own vertex
// shader programs (see docs/graphics/3d-drawing.md). Other calls that would
// have sent commands to the chip are accepted without effect for now.
// Functions that only do bookkeeping in memory (creating buffers and shaders,
// setting deferred states) still run as translated from the game.

#include "game_call.h"
#include "game_window.h"
#include "vertex_program.h"
#include "xbox_texture.h"

#include "retricky/core/log.h"

#include <algorithm>
#include <chrono>
#include <cmath>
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
// A vertex stream given by SetVertexShaderInput: a vertex buffer, the size
// of each vertex in it and where the first vertex starts.
struct Stream {
    std::uint32_t buffer = 0;
    std::uint32_t stride = 0;
    std::uint32_t offset = 0;
};
constexpr std::uint32_t kMaxStreams = 16;

struct Viewport {
    float x = 0;
    float y = 0;
    float width = 640;
    float height = 480;
    float minimumZ = 0;
    float maximumZ = 1;
};

struct DrawingState {
    std::uint32_t textures[kTextureStages] = {};
    std::uint32_t vertexShader = 0;
    std::uint32_t pixelShader = 0;

    // Vertex shader constants, and the values vertex attributes take when no
    // stream supplies them (the game passes its matrices this way).
    vertex_program::Constants constants = {};
    vertex_program::Inputs attributeValues = {};

    // Streams set with SetVertexShaderInput. While none are set, the vertices
    // come from stream 0 as set with SetStreamSource.
    std::vector<Stream> streams;
    Viewport viewport;

    // Render states recorded so far.
    bool depthTest = true; // ZEnable (Direct3D's default with a depth buffer).
    bool stencilTest = false;

    // Graphics chip settings given with SetRenderState_Simple, by method
    // number (see ChipMethod below).
    std::map<std::uint32_t, std::uint32_t> chipSettings;
};
DrawingState state;

// The graphics chip settings the game gives with SetRenderState_Simple. Each
// is the chip's method number for the setting; the values are OpenGL's
// numbers, as in game_window::RenderStates.
enum ChipMethod : std::uint32_t {
    kAlphaTestEnable = 0x0300,
    kBlendEnable = 0x0304,
    kAlphaFunction = 0x033C,
    kAlphaReference = 0x0340,
    kBlendSource = 0x0344,
    kBlendDestination = 0x0348,
    kBlendColour = 0x034C,
    kBlendEquation = 0x0350,
    kDepthFunction = 0x0354,
    kColourMask = 0x0358,
    kDepthWriteEnable = 0x035C,
    kStencilWriteMask = 0x0360,
    kStencilFunction = 0x0364,
    kStencilReference = 0x0368,
    kStencilReadMask = 0x036C,
    kStencilFail = 0x0370,
    kStencilDepthFail = 0x0374,
    kStencilPass = 0x0378,
};

// The vertex streams as the game's own SetStreamSource stores them, 12
// bytes for each stream: its vertex size (stride), then 8 bytes on, its
// vertex buffer.
constexpr std::uint32_t kStreamSources = 0x001748F8;
constexpr std::uint32_t kStreamSourceSize = 12;
constexpr std::uint32_t kStream0Stride = kStreamSources;
constexpr std::uint32_t kStream0Buffer = kStreamSources + 8;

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

// ---- Textures and pixel shaders of a draw ----

// A pixel shader object (its handle is its address) points at its
// D3DPIXELSHADERDEF, which follows it in memory.
constexpr std::uint32_t kPixelShaderDefinitionPointer = 8;
constexpr std::uint32_t kPixelShaderDefinitionSize = 60 * 4;

std::map<std::uint32_t, std::shared_ptr<const game_window::PixelShader>> pixelShaderCache;

// The current pixel shader's settings, or null if none is set.
std::shared_ptr<const game_window::PixelShader> currentPixelShader() {
    auto& memory = GameCall::memory();
    const std::uint32_t handle = state.pixelShader;
    if (handle == 0 || !memory.isRangeCommitted(handle, 12)) {
        return nullptr;
    }
    const std::uint32_t definition = memory.read32(handle + kPixelShaderDefinitionPointer);
    if (!memory.isRangeCommitted(definition, kPixelShaderDefinitionSize)) {
        return nullptr;
    }
    game_window::PixelShader shader;
    for (std::size_t i = 0; i < shader.definition.size(); ++i) {
        shader.definition[i] = memory.read32(definition + static_cast<std::uint32_t>(4 * i));
    }
    // The same object is handed out while the settings stay the same, so
    // the window can join draws that use it.
    auto& cached = pixelShaderCache[handle];
    if (!cached || *cached != shader) {
        cached = std::make_shared<const game_window::PixelShader>(shader);
    }
    return cached;
}

// What a draw is drawn with: the textures of all four stages, the pixel
// shader and the depth test. Linear textures are addressed in texels rather
// than 0 to 1, so their texture coordinates are scaled by uScale and vScale.
struct DrawSetup {
    game_window::DrawSettings settings;
    float uScale[kTextureStages] = {1, 1, 1, 1};
    float vScale[kTextureStages] = {1, 1, 1, 1};
};

// The render states for the next draw, from the settings the game made.
game_window::RenderStates currentRenderStates() {
    game_window::RenderStates states;
    auto setting = [](std::uint32_t method, std::uint32_t otherwise) {
        auto found = state.chipSettings.find(method);
        return found != state.chipSettings.end() ? found->second : otherwise;
    };
    states.blend = setting(kBlendEnable, 0) != 0;
    states.blendSource = setting(kBlendSource, states.blendSource);
    states.blendDestination = setting(kBlendDestination, states.blendDestination);
    states.blendEquation = setting(kBlendEquation, states.blendEquation);
    states.blendColour = setting(kBlendColour, states.blendColour);
    states.colourMask = setting(kColourMask, states.colourMask);
    states.depthTest = state.depthTest;
    states.depthWrite = setting(kDepthWriteEnable, 1) != 0;
    states.depthFunction = setting(kDepthFunction, states.depthFunction);
    states.alphaTest = setting(kAlphaTestEnable, 0) != 0;
    states.alphaFunction = setting(kAlphaFunction, states.alphaFunction);
    states.alphaReference = setting(kAlphaReference, states.alphaReference);
    states.stencilTest = state.stencilTest;
    states.stencilFunction = setting(kStencilFunction, states.stencilFunction);
    states.stencilReference = setting(kStencilReference, states.stencilReference);
    states.stencilReadMask = setting(kStencilReadMask, states.stencilReadMask);
    states.stencilWriteMask = setting(kStencilWriteMask, states.stencilWriteMask);
    states.stencilFail = setting(kStencilFail, states.stencilFail);
    states.stencilDepthFail = setting(kStencilDepthFail, states.stencilDepthFail);
    states.stencilPass = setting(kStencilPass, states.stencilPass);
    return states;
}

DrawSetup currentDrawSetup() {
    DrawSetup setup;
    for (std::uint32_t stage = 0; stage < kTextureStages; ++stage) {
        xbox_texture::Description description;
        setup.settings.textures[stage] = textureImage(state.textures[stage], description);
        if (setup.settings.textures[stage] && !description.swizzled) {
            setup.uScale[stage] = 1.0f / static_cast<float>(description.width);
            setup.vScale[stage] = 1.0f / static_cast<float>(description.height);
        }
    }
    setup.settings.pixelShader = currentPixelShader();
    setup.settings.states = currentRenderStates();
    return setup;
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

// Draws vertices from stream 0 if they are screen-space vertices, and
// returns whether it did. Used for draws with a fixed vertex format (an even
// vertex shader handle). vertexAt maps a position in the draw to a vertex
// number in the stream.
template <typename VertexNumber>
bool drawScreenVertices(std::uint32_t primitive, std::uint32_t count, VertexNumber vertexAt) {
    auto& memory = GameCall::memory();
    const std::uint32_t buffer = memory.read32(kStream0Buffer);
    const std::uint32_t stride = memory.read32(kStream0Stride);
    if (buffer == 0 || stride != kScreenVertexStride || count == 0 || !state.streams.empty()) {
        return false;
    }
    const std::uint32_t base = memory.read32(buffer + 4) | 0x80000000u;
    if (!memory.isCommitted(base) || memory.read32(base + vertexAt(0) * stride + 12) != kFloatOne) {
        return false; // Not screen-space vertices.
    }

    const DrawSetup setup = currentDrawSetup();
    std::vector<game_window::Vertex> triangles;
    for (std::uint32_t index : triangleOrder(primitive, count)) {
        const std::uint32_t address = base + vertexAt(index) * stride;
        if (!memory.isRangeCommitted(address, stride)) {
            return true;
        }
        game_window::Vertex vertex;
        vertex.x = readFloat(address);
        vertex.y = readFloat(address + 4);
        vertex.z = readFloat(address + 8);
        vertex.rhw = readFloat(address + 12);
        vertex.colour = memory.read32(address + 16);
        vertex.texture[0].u = readFloat(address + 20) * setup.uScale[0];
        vertex.texture[0].v = readFloat(address + 24) * setup.vScale[0];
        triangles.push_back(vertex);
    }
    game_window::drawTriangles(setup.settings, std::move(triangles));
    return true;
}

// ---- Drawing with the game's vertex shaders ----
//
// For shaders the game made with CreateVertexShader (odd handles), ReTricky
// reads each vertex's attributes from the streams, runs the shader's program
// (vertex_program.h) and draws the results. See docs/graphics/3d-drawing.md.

// The parts of a vertex shader object (at handle - 1) used here.
constexpr std::uint32_t kShaderAttributes = 0x28; // 16 entries of 16 bytes.
constexpr std::uint32_t kShaderAttributeSize = 16;
constexpr std::uint32_t kShaderCommandWordCount = 0x14;
constexpr std::uint32_t kShaderCommands = 0x168;
constexpr std::uint32_t kMaxShaderCommandWords = 1024;

// Constants -38 and -37: where every program moves the position into the
// viewport (scale, then offset).
constexpr std::size_t kViewportScale = vertex_program::kConstantBias - 38;
constexpr std::size_t kViewportOffset = vertex_program::kConstantBias - 37;

struct CachedProgram {
    std::uint64_t commandsHash = 0;
    vertex_program::Program program;
};
std::map<std::uint32_t, CachedProgram> programCache;

// The program of a shader handle, read again if the game changed the object.
const vertex_program::Program* shaderProgram(std::uint32_t handle) {
    auto& memory = GameCall::memory();
    const std::uint32_t object = handle - 1;
    if (!memory.isRangeCommitted(object, kShaderCommands)) {
        return nullptr;
    }
    const std::uint32_t wordCount = memory.read32(object + kShaderCommandWordCount);
    if (wordCount == 0 || wordCount > kMaxShaderCommandWords ||
        !memory.isRangeCommitted(object + kShaderCommands, wordCount * 4)) {
        return nullptr;
    }
    std::vector<std::uint32_t> words(wordCount);
    for (std::uint32_t i = 0; i < wordCount; ++i) {
        words[i] = memory.read32(object + kShaderCommands + 4 * i);
    }
    const std::uint64_t hash = hashBytes(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(words.data()), words.size() * 4));

    CachedProgram& cached = programCache[handle];
    if (cached.program.empty() || cached.commandsHash != hash) {
        cached.program = vertex_program::Program::fromCommands(words);
        cached.commandsHash = hash;
        retricky::core::logDebug("direct3d", "Vertex shader " + hex(handle) + " has " +
                                                 std::to_string(cached.program.size()) +
                                                 " instructions");
    }
    return cached.program.empty() ? nullptr : &cached.program;
}

// One vertex attribute as the shader object describes it.
struct Attribute {
    std::uint32_t stream = 0;
    std::uint32_t offset = 0;
    std::uint32_t type = 0;
    std::uint32_t components = 0; // 0: not read from a stream.
};

// Attribute types (the low 4 bits of the format; the next 4 bits are the
// number of components).
enum AttributeType : std::uint32_t {
    kColourBytes = 0,     // B, G, R, A bytes; read as R, G, B, A from 0 to 1.
    kNormalisedShort = 1, // Signed 16-bit, -1 to 1.
    kFloat = 2,
    kBytes = 4,        // Bytes in order, 0 to 1.
    kShort = 5,        // Signed 16-bit, not scaled.
    kPackedNormal = 6, // 11, 11 and 10 signed bits, -1 to 1.
};

float signedBits(std::uint32_t value, int firstBit, int bitCount) {
    const std::uint32_t raw = (value >> firstBit) & ((1u << bitCount) - 1u);
    const std::uint32_t signBit = 1u << (bitCount - 1);
    const int number = static_cast<int>(raw ^ signBit) - static_cast<int>(signBit);
    return std::max(-1.0f, static_cast<float>(number) / static_cast<float>(signBit - 1));
}

vertex_program::Vector readAttribute(const Attribute& attribute, std::uint32_t address) {
    auto& memory = GameCall::memory();
    vertex_program::Vector value{0, 0, 0, 1};
    for (std::uint32_t i = 0; i < attribute.components && i < 4; ++i) {
        const int component = static_cast<int>(i);
        switch (attribute.type) {
        case kColourBytes: {
            // Bytes B, G, R, A: swap the first and third to get R, G, B, A.
            const std::uint32_t byte = (i == 0) ? 2 : (i == 2) ? 0 : i;
            value[component] = static_cast<float>(memory.read8(address + byte)) / 255.0f;
            break;
        }
        case kNormalisedShort:
            value[component] = std::max(-1.0f, static_cast<float>(static_cast<std::int16_t>(
                                                   memory.read16(address + 2 * i))) /
                                                   32767.0f);
            break;
        case kFloat:
            value[component] = readFloat(address + 4 * i);
            break;
        case kBytes:
            value[component] = static_cast<float>(memory.read8(address + i)) / 255.0f;
            break;
        case kShort:
            value[component] =
                static_cast<float>(static_cast<std::int16_t>(memory.read16(address + 2 * i)));
            break;
        case kPackedNormal: {
            const std::uint32_t packed = memory.read32(address);
            value.x = signedBits(packed, 0, 11);
            value.y = signedBits(packed, 11, 11);
            value.z = signedBits(packed, 22, 10);
            return value;
        }
        default:
            break;
        }
    }
    return value;
}

std::uint32_t colourFromVector(const vertex_program::Vector& colour) {
    auto byte = [](float value) {
        return static_cast<std::uint32_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return (byte(colour.w) << 24) | (byte(colour.x) << 16) | (byte(colour.y) << 8) | byte(colour.z);
}

// Draws one draw call through the current vertex shader's program. Returns
// false if the draw is not one this can handle yet.
template <typename VertexNumber>
bool drawWithVertexShader(std::uint32_t primitive, std::uint32_t count, VertexNumber vertexAt) {
    auto& memory = GameCall::memory();
    const std::uint32_t handle = state.vertexShader;
    if ((handle & 1u) == 0 || count == 0) {
        return false;
    }
    const vertex_program::Program* program = shaderProgram(handle);
    if (program == nullptr) {
        return false;
    }

    const std::uint32_t object = handle - 1;
    std::array<Attribute, vertex_program::kInputCount> attributes;
    std::uint32_t streamsUsed = 0;
    for (std::uint32_t i = 0; i < vertex_program::kInputCount; ++i) {
        const std::uint32_t entry = object + kShaderAttributes + i * kShaderAttributeSize;
        const std::uint32_t format = memory.read32(entry + 8);
        attributes[i] = {memory.read32(entry), memory.read32(entry + 4), format & 0xF,
                         (format >> 4) & 0xF};
        if (attributes[i].components != 0) {
            streamsUsed = std::max(streamsUsed, attributes[i].stream + 1);
        }
    }

    // The streams: those given with SetVertexShaderInput, else those set
    // with SetStreamSource.
    std::vector<Stream> streams = state.streams;
    if (streams.empty()) {
        for (std::uint32_t i = 0; i < streamsUsed && i < kMaxStreams; ++i) {
            const std::uint32_t source = kStreamSources + i * kStreamSourceSize;
            streams.push_back({memory.read32(source + 8), memory.read32(source), 0});
        }
    }
    if (streamsUsed > streams.size()) {
        return false;
    }

    // Where each stream's vertices start.
    std::vector<std::uint32_t> streamStart(streams.size(), 0);
    for (std::size_t i = 0; i < streams.size(); ++i) {
        if (streams[i].buffer == 0 || !memory.isRangeCommitted(streams[i].buffer, 8)) {
            return false;
        }
        streamStart[i] = (memory.read32(streams[i].buffer + 4) | 0x80000000u) + streams[i].offset;
    }

    // The viewport constants, as Direct3D sets them: positions come out in
    // pixels, depth from 0 to 1.
    const Viewport& viewport = state.viewport;
    state.constants[kViewportScale] = {viewport.width / 2, -viewport.height / 2,
                                       viewport.maximumZ - viewport.minimumZ, 1};
    state.constants[kViewportOffset] = {viewport.x + viewport.width / 2,
                                        viewport.y + viewport.height / 2, viewport.minimumZ, 0};

    const DrawSetup setup = currentDrawSetup();

    // Each vertex is run once, however many triangles use it.
    std::map<std::uint32_t, std::pair<game_window::Vertex, bool>> shaded;
    auto shade = [&](std::uint32_t number) -> const std::pair<game_window::Vertex, bool>& {
        auto found = shaded.find(number);
        if (found != shaded.end()) {
            return found->second;
        }
        vertex_program::Inputs inputs = state.attributeValues;
        for (std::uint32_t i = 0; i < vertex_program::kInputCount; ++i) {
            const Attribute& attribute = attributes[i];
            if (attribute.components == 0) {
                continue;
            }
            const std::uint32_t address = streamStart[attribute.stream] +
                                          number * streams[attribute.stream].stride +
                                          attribute.offset;
            if (memory.isRangeCommitted(address, 16)) {
                inputs[i] = readAttribute(attribute, address);
            }
        }
        // What the outputs hold if the program does not write them.
        vertex_program::Outputs outputs = {};
        outputs[vertex_program::kDiffuse] = {1, 1, 1, 1};
        outputs[vertex_program::kSpecular] = {0, 0, 0, 1};
        for (std::uint32_t stage = 0; stage < kTextureStages; ++stage) {
            outputs[vertex_program::kTexture0 + stage] = {0, 0, 0, 1};
        }
        program->run(inputs, state.constants, outputs);

        const vertex_program::Vector& position = outputs[vertex_program::kPosition];
        game_window::Vertex vertex;
        vertex.x = position.x;
        vertex.y = position.y;
        vertex.z = position.z;
        vertex.rhw = 1.0f / position.w;
        vertex.colour = colourFromVector(outputs[vertex_program::kDiffuse]);
        vertex.specular = colourFromVector(outputs[vertex_program::kSpecular]);
        for (std::uint32_t stage = 0; stage < kTextureStages; ++stage) {
            const vertex_program::Vector& coordinates = outputs[vertex_program::kTexture0 + stage];
            vertex.texture[stage] = {coordinates.x * setup.uScale[stage],
                                     coordinates.y * setup.vScale[stage], coordinates.z,
                                     coordinates.w};
        }
        // A vertex behind the camera (w not above 0) cannot be drawn yet:
        // that needs clipping, which comes with the GPU drawing.
        const bool inFront =
            position.w > 0.0f && std::isfinite(position.x) && std::isfinite(position.y);
        return shaded.emplace(number, std::make_pair(vertex, inFront)).first->second;
    };

    std::vector<game_window::Vertex> triangles;
    const std::vector<std::uint32_t> order = triangleOrder(primitive, count);
    for (std::size_t corner = 0; corner + 2 < order.size(); corner += 3) {
        const auto& first = shade(vertexAt(order[corner]));
        const auto& second = shade(vertexAt(order[corner + 1]));
        const auto& third = shade(vertexAt(order[corner + 2]));
        if (first.second && second.second && third.second) {
            triangles.insert(triangles.end(), {first.first, second.first, third.first});
        }
    }
    game_window::drawTriangles(setup.settings, std::move(triangles));
    return true;
}

// Draws one draw call: through the vertex shader's program if the game made
// one (an odd handle), else as screen-space vertices.
template <typename VertexNumber>
void drawVertices(std::uint32_t primitive, std::uint32_t count, VertexNumber vertexAt) {
    if ((state.vertexShader & 1u) != 0) {
        drawWithVertexShader(primitive, count, vertexAt);
    } else {
        drawScreenVertices(primitive, count, vertexAt);
    }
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

// SetRenderState_Simple, fastcall: (chip command, value). The command is
// the chip's method number for one setting, with the number of values (1)
// in its top bits.
void replaced_SetRenderState_Simple(void) {
    GameCall call;
    constexpr std::uint32_t kMethodBits = 0x0003FFFF;
    state.chipSettings[call.ecx() & kMethodBits] = call.edx();
    call.finish(0);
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
// SetRenderState_ZEnable(value): 0 = no depth test, 1 = depth test (2, a
// w-buffer, is treated as 1).
void replaced_SetRenderState_ZEnable(void) {
    GameCall call;
    state.depthTest = call.argument(0) != 0;
    call.finish(1);
}
// SetRenderState_StencilEnable(value).
void replaced_SetRenderState_StencilEnable(void) {
    GameCall call;
    state.stencilTest = call.argument(0) != 0;
    call.finish(1);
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

// Clear(rectangle count, rectangles, flags, colour, depth, stencil). Clearing
// the colour clears the whole frame, depth and stencil included; clearing only
// the depth or stencil keeps the picture. Rectangles are not used yet.
void replaced_Clear(void) {
    GameCall call;
    constexpr std::uint32_t kClearDepth = 0x00000003;  // Depth and stencil.
    constexpr std::uint32_t kClearColour = 0x000000F0; // Red, green, blue and alpha.
    const std::uint32_t flags = call.argument(2);
    if ((flags & kClearColour) != 0) {
        game_window::clear(call.argument(3));
    } else if ((flags & kClearDepth) != 0) {
        game_window::clearDepth();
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
    GameCall call;
    // A viewport: X, Y, width and height in pixels, then the depth range.
    const std::uint32_t viewport = call.argument(0);
    if (viewport != 0) {
        auto& memory = GameCall::memory();
        state.viewport = {static_cast<float>(memory.read32(viewport)),
                          static_cast<float>(memory.read32(viewport + 4)),
                          static_cast<float>(memory.read32(viewport + 8)),
                          static_cast<float>(memory.read32(viewport + 12)),
                          readFloat(viewport + 16),
                          readFloat(viewport + 20)};
    }
    call.finish(1);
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
    auto vertexAt = [start](std::uint32_t index) { return start + index; };
    drawVertices(call.argument(0), call.argument(2), vertexAt);
    call.finish(3);
}
// DrawIndexedVertices(primitive type, vertex count, indices).
void replaced_DrawIndexedVertices(void) {
    GameCall call;
    noteNotDrawnYet("DrawIndexedVertices");
    const std::uint32_t indices = call.argument(2);
    describeDraw("DrawIndexedVertices", call.argument(0), 0, call.argument(1), indices);
    auto vertexAt = [indices](std::uint32_t index) {
        return static_cast<std::uint32_t>(GameCall::memory().read16(indices + 2 * index));
    };
    drawVertices(call.argument(0), call.argument(1), vertexAt);
    call.finish(3);
}
// SetVertexData4f(register, x, y, z, w).
void replaced_SetVertexData4f(void) {
    GameCall call;
    const std::uint32_t attribute = call.argument(0);
    if (attribute < vertex_program::kInputCount) {
        vertex_program::Vector& value = state.attributeValues[attribute];
        for (int i = 0; i < 4; ++i) {
            const std::uint32_t bits = call.argument(static_cast<std::uint32_t>(i) + 1);
            std::memcpy(&value[i], &bits, sizeof(float));
        }
    }
    call.finish(5);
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
    GameCall call;
    // Direct3D numbers the registers from -96.
    const int first = static_cast<std::int32_t>(call.argument(0)) + vertex_program::kConstantBias;
    const std::uint32_t data = call.argument(1);
    const int count = static_cast<int>(call.argument(2));
    for (int i = 0; i < count; ++i) {
        const int index = first + i;
        if (index < 0 || index >= vertex_program::kConstantCount) {
            continue;
        }
        vertex_program::Vector& constant = state.constants[static_cast<std::size_t>(index)];
        for (int component = 0; component < 4; ++component) {
            constant[component] =
                readFloat(data + static_cast<std::uint32_t>(16 * i + 4 * component));
        }
    }
    call.finish(3);
}
// SetVertexShaderInput(shader handle, stream count, streams). Each stream is
// a vertex buffer, the vertex size and an offset. A count of 0 goes back to
// the streams set with SetStreamSource.
void replaced_SetVertexShaderInput(void) {
    GameCall call;
    auto& memory = GameCall::memory();
    const std::uint32_t count = std::min(call.argument(1), kMaxStreams);
    const std::uint32_t streams = call.argument(2);
    state.streams.clear();
    for (std::uint32_t i = 0; i < count && streams != 0; ++i) {
        const std::uint32_t entry = streams + 12 * i;
        state.streams.push_back(
            {memory.read32(entry), memory.read32(entry + 4), memory.read32(entry + 8)});
    }
    call.finish(3);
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
