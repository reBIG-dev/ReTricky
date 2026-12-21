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
#include "game_cheats.h"
#include "game_window.h"
#include "texture_decoder.h"
#include "vertex_program.h"
#include "xbox_texture.h"

#include "retricky/core/log.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

namespace {

// Where the game's Direct3D keeps its device. See the documentation above.
constexpr std::uint32_t kDevice = 0x00174B30;
constexpr std::uint32_t kDevicePointer = 0x001776C0;
// Direct3D's copy of the cull mode render state.
constexpr std::uint32_t kCullModeCopy = 0x001748AC;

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
    std::uint32_t cullMode = game_window::RenderStates::kDrawBothSides;

    // Graphics chip settings given with SetRenderState_Simple, by method
    // number (see ChipMethod below).
    std::map<std::uint32_t, std::uint32_t> chipSettings;

    // Counts changes to the settings above, so the render states worked out
    // from them are only worked out again after a change.
    std::uint64_t renderStateChanges = 0;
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

// Time spent in each part of drawing, for the frame rate line in the log.
struct TimeSpent {
    std::chrono::steady_clock::duration drawing{};  // Draw calls, textures included.
    std::chrono::steady_clock::duration textures{}; // Checking and decoding textures.
    std::chrono::steady_clock::duration waiting{};  // Waiting for the next frame's time.
    std::uint64_t gpuProgramDraws = 0;              // Vertex programs run on the GPU.
    std::uint64_t processorProgramDraws = 0;        // Vertex programs run here.
    std::uint64_t processorVertices = 0;            // Vertices those shaded.
    // The longest time between two frames, from the end of one Present to
    // the start of the next: the game's own work plus drawing. Shows
    // stutters that the average hides (see endFrameTiming).
    std::chrono::steady_clock::duration longestFrame{};
};
TimeSpent timeSpent;

// Adds the time from its creation to its end to a total.
class Timer {
  public:
    explicit Timer(std::chrono::steady_clock::duration& total)
        : total_(total), start_(std::chrono::steady_clock::now()) {}
    ~Timer() {
        total_ += std::chrono::steady_clock::now() - start_;
    }
    Timer(const Timer&) = delete;
    Timer& operator=(const Timer&) = delete;

  private:
    std::chrono::steady_clock::duration& total_;
    std::chrono::steady_clock::time_point start_;
};

struct CachedTexture {
    xbox_texture::Description description;
    std::uint64_t contentHash = 0;
    std::uint64_t samplesHash = 0;
    std::uint64_t checkedAt = 0;
    std::uint64_t fullyCheckedAt = 0;
    std::shared_ptr<const game_window::TextureImage> image;
};
std::map<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>, CachedTexture> textureCache;

// Textures decoded so far, and how many of them had mip levels, for the log.
std::uint64_t texturesDecoded = 0;
std::uint64_t texturesWithMipLevels = 0;

std::uint64_t hashBytes(std::span<const std::uint8_t> bytes) {
    std::uint64_t hash = 0xCBF29CE484222325ull; // FNV-1a, 8 bytes at a time.
    std::size_t position = 0;
    for (; position + 8 <= bytes.size(); position += 8) {
        std::uint64_t word;
        std::memcpy(&word, bytes.data() + position, sizeof(word));
        hash = (hash ^ word) * 0x100000001B3ull;
    }
    for (; position < bytes.size(); ++position) {
        hash = (hash ^ bytes[position]) * 0x100000001B3ull;
    }
    return hash;
}

// A quick check for a changed texture: hashes 256 small pieces spread
// evenly over it, instead of every byte.
std::uint64_t hashSamples(std::span<const std::uint8_t> bytes) {
    constexpr std::size_t kSamples = 256;
    constexpr std::size_t kSampleSize = 8;
    if (bytes.size() <= kSamples * kSampleSize * 2) {
        return hashBytes(bytes);
    }
    std::uint64_t hash = 0xCBF29CE484222325ull;
    const std::size_t gap = (bytes.size() - kSampleSize) / (kSamples - 1);
    for (std::size_t i = 0; i < kSamples; ++i) {
        std::uint64_t word;
        std::memcpy(&word, bytes.data() + i * gap, sizeof(word));
        hash = (hash ^ word) * 0x100000001B3ull;
    }
    return hash;
}

// How often, in frames, a texture is checked byte by byte for changes the
// quick check can miss.
constexpr std::uint64_t kFullCheckFrames = 60;

// Logs textures that take long to decode, so slow formats can be found.
constexpr auto kSlowDecode = std::chrono::milliseconds(4);
constexpr int kMostSlowDecodesLogged = 100;

// Called on the decoding threads.
void reportSlowDecode(const xbox_texture::Description& texture,
                      std::chrono::steady_clock::duration took) {
    static std::atomic<int> logged = 0;
    if (took < kSlowDecode || logged.fetch_add(1) >= kMostSlowDecodesLogged) {
        return;
    }
    const double milliseconds = std::chrono::duration<double, std::milli>(took).count();
    char line[160];
    std::snprintf(line, sizeof(line), "Texture %ux%u, format %s%s, took %.1f ms to decode",
                  texture.width, texture.height, hex(texture.colourFormat).c_str(),
                  texture.swizzled ? " (swizzled)" : "", milliseconds);
    retricky::core::logInfo("direct3d", line);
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

    // Most draws use textures already checked this frame.
    CachedTexture& cached = textureCache[{data, format, size}];
    if (cached.image && cached.checkedAt == presentCount) {
        found = cached.description;
        return cached.image;
    }

    if (!xbox_texture::describe(format, size, found)) {
        static std::set<std::uint32_t> reported;
        if (reported.insert(found.colourFormat).second) {
            retricky::core::logInfo("direct3d", "Texture format " + hex(found.colourFormat) +
                                                    " is not decoded yet");
        }
        return nullptr;
    }
    // The mip levels are read too if they are all in memory, else only the
    // full-size picture.
    std::uint32_t bytes = found.allLevelsSize();
    if (!memory.isRangeCommitted(data, bytes)) {
        found.levels = 1;
        bytes = found.dataSize();
        if (!memory.isRangeCommitted(data, bytes)) {
            return nullptr;
        }
    }

    Timer timer(timeSpent.textures);
    const std::span<const std::uint8_t> content(
        reinterpret_cast<const std::uint8_t*>(memory.hostPointer(data)), bytes);
    // Most textures never change, so a full check runs only when the quick
    // one sees a change, or once every kFullCheckFrames frames.
    const std::uint64_t samples = hashSamples(content);
    const bool fullCheckDue = presentCount >= cached.fullyCheckedAt + kFullCheckFrames;
    if (!cached.image || samples != cached.samplesHash || fullCheckDue) {
        const std::uint64_t hash = hashBytes(content);
        if (!cached.image || hash != cached.contentHash) {
            // Decoded on another thread (see texture_decoder.h), from a copy,
            // as the game may change its texture before then. The window
            // waits for the pixels when it first uploads the image.
            auto image = std::make_shared<game_window::TextureImage>();
            image->width = found.width;
            image->height = found.height;
            image->levels = found.levels;
            ++texturesDecoded;
            texturesWithMipLevels += found.levels > 1 ? 1 : 0;
            auto copy = std::make_shared<std::vector<std::uint8_t>>(content.begin(), content.end());
            image->decoded = texture_decoder::runLater([image, copy, description = found] {
                const auto decodeStart = std::chrono::steady_clock::now();
                image->pixels = xbox_texture::decode(description, *copy);
                for (std::uint32_t level = 1; level < description.levels; ++level) {
                    image->smallerLevels.push_back(
                        xbox_texture::decodeLevel(description, *copy, level));
                }
                reportSlowDecode(description, std::chrono::steady_clock::now() - decodeStart);
            });
            cached.image = std::move(image);
            cached.description = found;
            cached.contentHash = hash;
        }
        cached.samplesHash = samples;
        cached.fullyCheckedAt = presentCount;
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

// Logs the first time each pixel shader is met that reads the fog register,
// to see where the game uses fog. Inputs are one byte each, four to a word;
// the register is the low 4 bits of the byte.
void reportFogUse(std::uint32_t handle, const game_window::PixelShader& shader) {
    constexpr std::uint32_t kFogRegister = 0x3;
    constexpr std::size_t kAlphaInputs = 0;
    constexpr std::size_t kFinalInputsAToD = 8;
    constexpr std::size_t kFinalInputsEToG = 9;
    constexpr std::size_t kRgbInputs = 34;
    constexpr std::size_t kCombinerCount = 53;
    auto readsFog = [&](std::uint32_t word, int firstByte) {
        for (int byte = firstByte; byte < 4; ++byte) {
            if (((word >> (8 * byte)) & 0xF) == kFogRegister) {
                return true;
            }
        }
        return false;
    };
    const auto& words = shader.definition;
    bool reads = readsFog(words[kFinalInputsAToD], 0) || readsFog(words[kFinalInputsEToG], 1);
    const std::uint32_t stageCount = std::min<std::uint32_t>(words[kCombinerCount] & 0xFF, 8);
    for (std::uint32_t stage = 0; stage < stageCount; ++stage) {
        reads = reads || readsFog(words[kRgbInputs + stage], 0) ||
                readsFog(words[kAlphaInputs + stage], 0);
    }
    static std::set<std::uint32_t> reported;
    if (reads && reported.insert(handle).second) {
        retricky::core::logInfo("direct3d", "Pixel shader " + hex(handle) + " uses fog");
    }
}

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
    // The same object is handed out while the settings stay the same, so
    // the window can join draws that use it. (The Xbox is little-endian like
    // the PCs ReTricky runs on, so the words can be compared as they are.)
    static_assert(sizeof(game_window::PixelShader::definition) == kPixelShaderDefinitionSize);
    const std::byte* settings = memory.hostPointer(definition);
    auto& cached = pixelShaderCache[handle];
    if (!cached ||
        std::memcmp(cached->definition.data(), settings, kPixelShaderDefinitionSize) != 0) {
        auto shader = std::make_shared<game_window::PixelShader>();
        std::memcpy(shader->definition.data(), settings, kPixelShaderDefinitionSize);
        reportFogUse(handle, *shader);
        cached = std::move(shader);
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
game_window::RenderStates renderStatesFromSettings() {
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
    states.cullMode = state.cullMode;
    states.stencilFunction = setting(kStencilFunction, states.stencilFunction);
    states.stencilReference = setting(kStencilReference, states.stencilReference);
    states.stencilReadMask = setting(kStencilReadMask, states.stencilReadMask);
    states.stencilWriteMask = setting(kStencilWriteMask, states.stencilWriteMask);
    states.stencilFail = setting(kStencilFail, states.stencilFail);
    states.stencilDepthFail = setting(kStencilDepthFail, states.stencilDepthFail);
    states.stencilPass = setting(kStencilPass, states.stencilPass);
    return states;
}

// The same, worked out again only when a setting has changed: most draws
// follow other draws with the same settings.
const game_window::RenderStates& currentRenderStates() {
    static game_window::RenderStates states;
    static std::uint64_t workedOutAt = ~std::uint64_t{0};
    if (workedOutAt != state.renderStateChanges) {
        states = renderStatesFromSettings();
        workedOutAt = state.renderStateChanges;
    }
    return states;
}

// Direct3D's fog render states, in its render state table (see
// "Fog" in docs/graphics/3d-drawing.md).
constexpr std::uint32_t kFogEnable = 0x001747F8;
constexpr std::uint32_t kFogTableMode = 0x001747FC;
constexpr std::uint32_t kFogStart = 0x00174800;
constexpr std::uint32_t kFogEnd = 0x00174804;
constexpr std::uint32_t kFogDensity = 0x00174808;
constexpr std::uint32_t kFogColour = 0x00174888;

// Direct3D's fog table modes.
enum FogTableMode : std::uint32_t {
    kFogTableNone = 0,
    kFogTableExponential = 1,
    kFogTableExponentialSquared = 2,
    kFogTableLinear = 3,
};

game_window::Fog currentFog() {
    auto& memory = GameCall::memory();
    game_window::Fog fog;
    if (memory.read32(kFogEnable) == 0) {
        return fog;
    }
    switch (memory.read32(kFogTableMode)) {
    case kFogTableNone:
        fog.mode = game_window::Fog::kFromProgram;
        break;
    case kFogTableLinear:
        fog.mode = game_window::Fog::kLinear;
        break;
    case kFogTableExponential:
        fog.mode = game_window::Fog::kExponential;
        break;
    default:
        fog.mode = game_window::Fog::kExponentialSquared;
        break;
    }
    fog.start = readFloat(kFogStart);
    fog.end = readFloat(kFogEnd);
    fog.density = readFloat(kFogDensity);
    fog.colour = memory.read32(kFogColour);

    // Logs the first few different fog settings, to see how the game uses fog.
    static game_window::Fog lastReported;
    static int reports = 0;
    constexpr int kMostReports = 20;
    if (!(fog == lastReported) && reports < kMostReports) {
        lastReported = fog;
        ++reports;
        char line[160];
        std::snprintf(line, sizeof(line),
                      "Fog mode %u, start %.1f, end %.1f, density %.4f, colour %08X", fog.mode,
                      fog.start, fog.end, fog.density, fog.colour);
        retricky::core::logInfo("direct3d", line);
    }
    return fog;
}

// Direct3D's texture stage states, in its table of them: 32 words for each
// stage, each word one state (see docs/graphics/direct3d-replacement.md). The
// game's version of Direct3D numbers them differently from later ones.
constexpr std::uint32_t kTextureStageStates = 0x001744B0;
constexpr std::uint32_t kStatesPerStage = 32;
enum TextureStageState : std::uint32_t {
    kAddressU = 10,
    kAddressV = 11,
    kAddressW = 12,
    kMagnifyFilter = 13,
    kMinifyFilter = 14,
    kMipFilter = 15,
    kMipLevelBias = 16,
    kMaxAnisotropy = 18,
};

// The furthest the mip level bias can move from the level the GPU picks.
constexpr float kMostMipLevelBias = 4.0f;

// How a texture stage reads its texture, from the game's texture stage
// states. States the game never set are 0, which reads as Direct3D's own
// starting values.
game_window::TextureSampling textureSampling(std::uint32_t stage) {
    auto& memory = GameCall::memory();
    auto stageState = [&](std::uint32_t number) {
        return memory.read32(kTextureStageStates + (stage * kStatesPerStage + number) * 4);
    };
    auto stateOr = [&](std::uint32_t number, std::uint32_t otherwise) {
        const std::uint32_t value = stageState(number);
        return value != 0 ? value : otherwise;
    };
    using Sampling = game_window::TextureSampling;
    Sampling sampling;
    sampling.addressU = stateOr(kAddressU, Sampling::kWrap);
    sampling.addressV = stateOr(kAddressV, Sampling::kWrap);
    sampling.addressW = stateOr(kAddressW, Sampling::kWrap);
    sampling.magnifyFilter = stateOr(kMagnifyFilter, Sampling::kPoint);
    sampling.minifyFilter = stateOr(kMinifyFilter, Sampling::kPoint);
    sampling.mipFilter = stageState(kMipFilter);
    sampling.maxAnisotropy = std::max(1u, stageState(kMaxAnisotropy));
    // The bias is a float, stored as its bits.
    const float bias =
        readFloat(kTextureStageStates + (stage * kStatesPerStage + kMipLevelBias) * 4);
    if (std::isfinite(bias)) {
        sampling.mipLevelBias = std::clamp(bias, -kMostMipLevelBias, kMostMipLevelBias);
    }
    return sampling;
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
        if (setup.settings.textures[stage]) {
            setup.settings.sampling[stage] = textureSampling(stage);
        }
    }
    setup.settings.pixelShader = currentPixelShader();
    setup.settings.states = currentRenderStates();
    setup.settings.fog = currentFog();
    return setup;
}

// Turns the vertex numbers of one draw into a list of triangles, three
// numbers each, in order (which the caller keeps, so its memory is reused).
void triangleOrder(std::uint32_t primitive, std::uint32_t count,
                   std::vector<std::uint32_t>& order) {
    order.clear();
    order.reserve(3 * static_cast<std::size_t>(count));
    auto add = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
        order.push_back(a);
        order.push_back(b);
        order.push_back(c);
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
}

// ---- Logging flat draws, to work out the HUD's layout ----
//
// With --log-flat-draws, the flat draws (those drawn with w = 1: menus, the
// HUD and text) of one frame every 20 seconds are logged: where each one is
// on the game's 640 x 480 screen, and the game code addresses on the stack
// when it was drawn, which tell apart the parts of the game that drew it.
// So that screens shown only briefly (such as the course screen while a
// race loads) are logged too, a frame is also logged when the number of draw
// calls changes a lot from one frame to the next, at most once a second.

struct FlatDrawLog {
    bool thisFrame = false; // Logging the draws of the frame being drawn.
    int drawsLogged = 0;
    std::chrono::steady_clock::time_point nextFrameAt{};
    // Draw calls in the frame being drawn and the one before.
    int drawCalls = 0;
    int drawCallsLastFrame = 0;
    std::chrono::steady_clock::time_point nextChangeLoggedAt{};
};
FlatDrawLog flatDrawLog;

constexpr std::chrono::seconds kTimeBetweenLoggedFrames{20};
constexpr std::chrono::seconds kTimeBetweenLoggedChanges{1};
constexpr int kMostFlatDrawsLoggedPerFrame = 400;

// True if the number of draw calls changed enough between two frames to be a
// new screen.
bool looksLikeNewScreen(int drawCalls, int drawCallsBefore) {
    constexpr int kSmallestChange = 10;
    const int change = std::abs(drawCalls - drawCallsBefore);
    return change >= std::max(kSmallestChange, drawCallsBefore / 5);
}

// Called at each Present: ends the logged frame, and picks the next one.
void startOrEndFlatDrawLog() {
    if (!game_window::logFlatDraws()) {
        return;
    }
    if (flatDrawLog.thisFrame) {
        retricky::core::logInfo("direct3d", "End of frame " + std::to_string(presentCount) + ": " +
                                                std::to_string(flatDrawLog.drawsLogged) +
                                                " flat draws");
        flatDrawLog.thisFrame = false;
    }
    const auto now = std::chrono::steady_clock::now();
    const bool newScreen =
        looksLikeNewScreen(flatDrawLog.drawCalls, flatDrawLog.drawCallsLastFrame) &&
        now >= flatDrawLog.nextChangeLoggedAt;
    flatDrawLog.drawCallsLastFrame = flatDrawLog.drawCalls;
    flatDrawLog.drawCalls = 0;
    if (now >= flatDrawLog.nextFrameAt || newScreen) {
        flatDrawLog.thisFrame = true;
        flatDrawLog.drawsLogged = 0;
        flatDrawLog.nextChangeLoggedAt = now + kTimeBetweenLoggedChanges;
        if (!newScreen) {
            flatDrawLog.nextFrameAt = now + kTimeBetweenLoggedFrames;
        }
        retricky::core::logInfo("direct3d",
                                "Flat draws of frame " + std::to_string(presentCount + 1) + ":");
    }
}

// The values near the top of the game's stack that point into its code,
// newest first. Most are return addresses: the game functions that led to
// this draw.
std::string codeAddressesOnStack() {
    constexpr std::uint32_t kCodeStart = 0x00011000; // Start of the game's code.
    constexpr std::uint32_t kCodeEnd = 0x001872E0;   // Start of its read-only data.
    constexpr std::uint32_t kWordsToScan = 96;
    constexpr int kMostAddresses = 10;
    auto& memory = GameCall::memory();
    RetrickyRegisters registers{};
    retricky_read_registers(&registers);
    std::string text;
    int found = 0;
    for (std::uint32_t i = 0; i < kWordsToScan && found < kMostAddresses; ++i) {
        const std::uint32_t address = registers.esp + 4 * i;
        if (!memory.isCommitted(address)) {
            break;
        }
        const std::uint32_t value = memory.read32(address);
        if (value >= kCodeStart && value < kCodeEnd) {
            text += " " + hex(value);
            ++found;
        }
    }
    return text;
}

// Logs one flat draw of the logged frame, given its corners on the screen.
void logFlatDraw(const char* kind, const std::vector<game_window::Vertex>& corners) {
    if (!flatDrawLog.thisFrame || corners.empty() ||
        flatDrawLog.drawsLogged >= kMostFlatDrawsLoggedPerFrame) {
        return;
    }
    float left = corners[0].x;
    float right = corners[0].x;
    float top = corners[0].y;
    float bottom = corners[0].y;
    for (const game_window::Vertex& corner : corners) {
        left = std::min(left, corner.x);
        right = std::max(right, corner.x);
        top = std::min(top, corner.y);
        bottom = std::max(bottom, corner.y);
    }
    ++flatDrawLog.drawsLogged;
    char line[200];
    std::snprintf(line, sizeof(line),
                  "Flat draw %d (%s): x %.0f to %.0f, y %.0f to %.0f, %zu corners, "
                  "vertex shader %08X, texture %08X, from",
                  flatDrawLog.drawsLogged, kind, static_cast<double>(left),
                  static_cast<double>(right), static_cast<double>(top), static_cast<double>(bottom),
                  corners.size(), state.vertexShader, state.textures[0]);
    retricky::core::logInfo("direct3d", line + codeAddressesOnStack());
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

    DrawSetup setup = currentDrawSetup();
    setup.settings.fog = {}; // Screen-space vertices carry no fog distance.
    static std::vector<std::uint32_t> order;
    triangleOrder(primitive, count, order);
    std::vector<game_window::Vertex> triangles;
    for (std::uint32_t index : order) {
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
    logFlatDraw("screen vertices", triangles);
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
    std::vector<std::uint32_t> commands; // As read from the shader object.
    vertex_program::Program program;
    // Its instructions, shared with the draws that run it on the GPU.
    std::shared_ptr<const std::vector<std::uint32_t>> instructionWords;
};
std::map<std::uint32_t, CachedProgram> programCache;

// The program of a shader handle, read again if the game changed the object.
const CachedProgram* shaderProgram(std::uint32_t handle) {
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
    // Compared with the commands read last time, in place: copying them
    // first would cost more than the comparison.
    const std::byte* commands = memory.hostPointer(object + kShaderCommands);
    CachedProgram& cached = programCache[handle];
    if (cached.program.empty() || cached.commands.size() != wordCount ||
        std::memcmp(cached.commands.data(), commands, wordCount * 4) != 0) {
        cached.commands.resize(wordCount);
        std::memcpy(cached.commands.data(), commands, wordCount * 4);
        cached.program = vertex_program::Program::fromCommands(cached.commands);
        cached.instructionWords =
            std::make_shared<const std::vector<std::uint32_t>>(cached.program.instructionWords());
        retricky::core::logDebug("direct3d", "Vertex shader " + hex(handle) + " has " +
                                                 std::to_string(cached.program.size()) +
                                                 " instructions");
    }
    return cached.program.empty() ? nullptr : &cached;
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

// Reads one attribute from a vertex in memory already checked to be there
// (data is where the attribute starts, in the host's view of game memory).
vertex_program::Vector readAttribute(const Attribute& attribute, const std::byte* data) {
    auto number = [data]<typename T>(T, std::size_t byteOffset) {
        T value;
        std::memcpy(&value, data + byteOffset, sizeof(T));
        return value;
    };
    vertex_program::Vector value{0, 0, 0, 1};
    for (std::uint32_t i = 0; i < attribute.components && i < 4; ++i) {
        const int component = static_cast<int>(i);
        switch (attribute.type) {
        case kColourBytes: {
            // Bytes B, G, R, A: swap the first and third to get R, G, B, A.
            const std::uint32_t byte = (i == 0) ? 2 : (i == 2) ? 0 : i;
            value[component] = static_cast<float>(number(std::uint8_t{}, byte)) / 255.0f;
            break;
        }
        case kNormalisedShort:
            value[component] =
                std::max(-1.0f, static_cast<float>(number(std::int16_t{}, 2 * i)) / 32767.0f);
            break;
        case kFloat:
            value[component] = number(float{}, 4 * i);
            break;
        case kBytes:
            value[component] = static_cast<float>(number(std::uint8_t{}, i)) / 255.0f;
            break;
        case kShort:
            value[component] = static_cast<float>(number(std::int16_t{}, 2 * i));
            break;
        case kPackedNormal: {
            const std::uint32_t packed = number(std::uint32_t{}, 0);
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

// A vertex after the program has run.
struct ShadedVertex {
    game_window::Vertex vertex;
    // A vertex behind the camera (w not above 0) cannot be drawn yet: that
    // needs clipping.
    bool inFront = false;
};

// What an output register holds if the program does not write it.
vertex_program::Vector defaultOutput(std::size_t output) {
    if (output == vertex_program::kDiffuse) {
        return {1, 1, 1, 1};
    }
    if (output == vertex_program::kSpecular ||
        (output >= vertex_program::kTexture0 && output <= vertex_program::kTexture3)) {
        return {0, 0, 0, 1};
    }
    return {};
}

// Turns a program's outputs into a vertex to draw.
ShadedVertex finishVertex(const vertex_program::Outputs& outputs, const DrawSetup& setup) {
    const vertex_program::Vector& position = outputs[vertex_program::kPosition];
    ShadedVertex shaded;
    game_window::Vertex& vertex = shaded.vertex;
    vertex.x = position.x;
    vertex.y = position.y;
    vertex.z = position.z;
    vertex.rhw = 1.0f / position.w;
    vertex.colour = colourFromVector(outputs[vertex_program::kDiffuse]);
    vertex.specular = colourFromVector(outputs[vertex_program::kSpecular]);
    for (std::uint32_t stage = 0; stage < kTextureStages; ++stage) {
        const vertex_program::Vector& coordinates = outputs[vertex_program::kTexture0 + stage];
        vertex.texture[stage] = {coordinates.x * setup.uScale[stage],
                                 coordinates.y * setup.vScale[stage], coordinates.z, coordinates.w};
    }
    shaded.inFront = position.w > 0.0f && std::isfinite(position.x) && std::isfinite(position.y);
    return shaded;
}

// Runs a program for one vertex.
ShadedVertex shadeVertex(const vertex_program::Program& program,
                         const vertex_program::Inputs& inputs, vertex_program::Constants& constants,
                         const DrawSetup& setup) {
    vertex_program::Outputs outputs;
    for (std::size_t output = 0; output < outputs.size(); ++output) {
        outputs[output] = defaultOutput(output);
    }
    program.run(inputs, constants, outputs);
    return finishVertex(outputs, setup);
}

// Copies one vertex's value into a group register.
void setLane(vertex_program::GroupVector& target, std::size_t lane,
             const vertex_program::Vector& value) {
    target.components[0][lane] = value.x;
    target.components[1][lane] = value.y;
    target.components[2][lane] = value.z;
    target.components[3][lane] = value.w;
}

vertex_program::Vector getLane(const vertex_program::GroupVector& source, std::size_t lane) {
    return {source.components[0][lane], source.components[1][lane], source.components[2][lane],
            source.components[3][lane]};
}

// Turns one vertex of a group's outputs into a vertex to draw.
ShadedVertex finishGroupVertex(const vertex_program::GroupOutputs& outputs, std::size_t lane,
                               const DrawSetup& setup) {
    vertex_program::Outputs vertexOutputs;
    for (std::size_t output :
         {std::size_t{vertex_program::kPosition}, std::size_t{vertex_program::kDiffuse},
          std::size_t{vertex_program::kSpecular}}) {
        vertexOutputs[output] = getLane(outputs[output], lane);
    }
    for (std::size_t stage = 0; stage < kTextureStages; ++stage) {
        const std::size_t output = vertex_program::kTexture0 + stage;
        vertexOutputs[output] = getLane(outputs[output], lane);
    }
    return finishVertex(vertexOutputs, setup);
}

// ---- Visibility tests ----
//
// The game draws a small quad where the sun is, between BeginVisibilityTest
// and EndVisibilityTest, then asks with GetVisibilityTestResult how many of
// its pixels were drawn, to fade the sun's glare. On the Xbox the graphics
// chip counted them.
//
// ReTricky gives each test a serial number and marks the quad's draws with
// it (game_window::VisibilityTest). The window then counts the pixels of
// those draws that pass the depth test, so that the sun hides behind what is
// drawn in front of it, and hands the count back a frame or two later
// (game_window::visibilityTestPixels). Until a count is back, and where the
// GPU can't count (the software drawer, or a draw whose program runs on the
// processor), the result is the quad's area on the screen, worked out here.

struct VisibilityTest {
    bool open = false;        // Between BeginVisibilityTest and EndVisibilityTest.
    std::uint32_t serial = 0; // Given to the window's draws for this test.
    double pixels = 0;        // Pixels covered by the draws since it began.
    // The part of the screen the draws cover, in game pixels.
    float left = 0, top = 0, right = 0, bottom = 0;
};
VisibilityTest visibilityTest;
std::uint32_t lastVisibilityTestSerial = 0;

// A finished test, kept under the number the game gave it.
struct FinishedVisibilityTest {
    std::uint32_t serial = 0;
    std::uint32_t pixelsOnScreen = 0; // Without checking the depth.
};
// The last few tests of each of the game's numbers, newest last.
constexpr std::size_t kTestsKeptPerNumber = 4;
std::map<std::uint32_t, std::vector<FinishedVisibilityTest>> visibilityResults;

struct ScreenPoint {
    float x;
    float y;
};

// Cuts a polygon down to the part on one side of a line: where
// inside(point) is true. crossing(a, b) gives the point where the edge from
// a to b crosses the line.
template <typename Inside, typename Crossing>
std::vector<ScreenPoint> keepInside(const std::vector<ScreenPoint>& polygon, Inside inside,
                                    Crossing crossing) {
    std::vector<ScreenPoint> kept;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const ScreenPoint& from = polygon[i];
        const ScreenPoint& to = polygon[(i + 1) % polygon.size()];
        if (inside(from)) {
            kept.push_back(from);
        }
        if (inside(from) != inside(to)) {
            kept.push_back(crossing(from, to));
        }
    }
    return kept;
}

// The area in pixels of the part of a triangle inside the viewport. Also
// widens the open visibility test's box to take in that part.
double areaOnScreen(ScreenPoint a, ScreenPoint b, ScreenPoint c, const Viewport& viewport) {
    std::vector<ScreenPoint> polygon = {a, b, c};
    // On wide screens the game squeezes the whole width into its own 640
    // pixels (see game_window::sceneStretch), so the viewport is the limit.
    const float left = viewport.x;
    const float top = viewport.y;
    const float right = viewport.x + viewport.width;
    const float bottom = viewport.y + viewport.height;
    auto atX = [](ScreenPoint p, ScreenPoint q, float x) {
        return ScreenPoint{x, p.y + (q.y - p.y) * (x - p.x) / (q.x - p.x)};
    };
    auto atY = [](ScreenPoint p, ScreenPoint q, float y) {
        return ScreenPoint{p.x + (q.x - p.x) * (y - p.y) / (q.y - p.y), y};
    };
    polygon = keepInside(
        polygon, [&](ScreenPoint p) { return p.x >= left; },
        [&](ScreenPoint p, ScreenPoint q) { return atX(p, q, left); });
    polygon = keepInside(
        polygon, [&](ScreenPoint p) { return p.x <= right; },
        [&](ScreenPoint p, ScreenPoint q) { return atX(p, q, right); });
    polygon = keepInside(
        polygon, [&](ScreenPoint p) { return p.y >= top; },
        [&](ScreenPoint p, ScreenPoint q) { return atY(p, q, top); });
    polygon = keepInside(
        polygon, [&](ScreenPoint p) { return p.y <= bottom; },
        [&](ScreenPoint p, ScreenPoint q) { return atY(p, q, bottom); });

    for (const ScreenPoint& p : polygon) {
        visibilityTest.left = std::min(visibilityTest.left, p.x);
        visibilityTest.top = std::min(visibilityTest.top, p.y);
        visibilityTest.right = std::max(visibilityTest.right, p.x);
        visibilityTest.bottom = std::max(visibilityTest.bottom, p.y);
    }

    // The shoelace formula.
    double twiceArea = 0;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const ScreenPoint& p = polygon[i];
        const ScreenPoint& q = polygon[(i + 1) % polygon.size()];
        twiceArea += static_cast<double>(p.x) * q.y - static_cast<double>(q.x) * p.y;
    }
    return std::abs(twiceArea) / 2;
}

// A draw's vertices as its program reads them: where each attribute is, and
// where each stream's vertices start.
struct ProgramInputs {
    const std::array<Attribute, vertex_program::kInputCount>& attributes;
    const std::vector<Stream>& streams;
    const std::vector<std::uint32_t>& streamStart;
};

// Runs a program on the processor for one vertex, by its number.
ShadedVertex shadeVertexNumber(const vertex_program::Program& program, const ProgramInputs& draw,
                               std::uint32_t number, vertex_program::Constants& constants,
                               const DrawSetup& setup) {
    auto& memory = GameCall::memory();
    vertex_program::Inputs inputs = state.attributeValues;
    for (std::uint32_t a = 0; a < vertex_program::kInputCount; ++a) {
        const Attribute& attribute = draw.attributes[a];
        if (attribute.components != 0) {
            const std::uint32_t address = draw.streamStart[attribute.stream] +
                                          number * draw.streams[attribute.stream].stride +
                                          attribute.offset;
            inputs[a] = readAttribute(attribute, memory.hostPointer(address));
        }
    }
    return shadeVertex(program, inputs, constants, setup);
}

// In the logged frame (see logFlatDraw), runs a draw's program on the
// processor and logs the draw if it is flat: every vertex with w = 1.
void logProgramDrawIfFlat(const vertex_program::Program& program, const ProgramInputs& draw,
                          const std::vector<std::uint32_t>& numbers, const DrawSetup& setup) {
    if (!flatDrawLog.thisFrame) {
        return;
    }
    vertex_program::Constants constants = state.constants;
    std::vector<game_window::Vertex> corners;
    corners.reserve(numbers.size());
    for (std::uint32_t number : numbers) {
        const ShadedVertex shaded = shadeVertexNumber(program, draw, number, constants, setup);
        if (shaded.vertex.rhw != 1.0f) {
            return; // Part of the 3D scene.
        }
        corners.push_back(shaded.vertex);
    }
    logFlatDraw("vertex program", corners);
}

// Runs a draw's program on the processor (visibility test quads are only a
// few vertices) and adds the pixels its triangles cover to the open test.
// numbers holds three vertex numbers per triangle.
void addVisiblePixels(const vertex_program::Program& program, const ProgramInputs& draw,
                      const std::vector<std::uint32_t>& numbers, const DrawSetup& setup) {
    vertex_program::Constants constants = state.constants;
    auto shade = [&](std::uint32_t number) {
        return shadeVertexNumber(program, draw, number, constants, setup);
    };
    for (std::size_t i = 0; i + 2 < numbers.size(); i += 3) {
        const ShadedVertex a = shade(numbers[i]);
        const ShadedVertex b = shade(numbers[i + 1]);
        const ShadedVertex c = shade(numbers[i + 2]);
        if (!a.inFront || !b.inFront || !c.inFront) {
            continue; // Behind the camera: not on the screen.
        }
        visibilityTest.pixels += areaOnScreen({a.vertex.x, a.vertex.y}, {b.vertex.x, b.vertex.y},
                                              {c.vertex.x, c.vertex.y}, state.viewport);
    }
}

// ---- Drawing with the vertex program run on the GPU ----

// The constants last handed to the GPU. Draws share them until they change,
// which is rare (the game passes its matrices as vertex attributes instead).
std::shared_ptr<const std::array<float, 192 * 4>> sharedConstants() {
    static std::shared_ptr<const std::array<float, 192 * 4>> last;
    static_assert(sizeof(vertex_program::Constants) == sizeof(std::array<float, 192 * 4>));
    if (!last || std::memcmp(last->data(), state.constants.data(), sizeof(*last)) != 0) {
        auto constants = std::make_shared<std::array<float, 192 * 4>>();
        std::memcpy(constants->data(), state.constants.data(), sizeof(*constants));
        last = std::move(constants);
    }
    return last;
}

// What drawOnGpu needs from drawWithVertexShader.
struct GpuDraw {
    std::shared_ptr<const std::vector<std::uint32_t>> instructions;
    const std::array<Attribute, vertex_program::kInputCount>& attributes;
    const std::vector<Stream>& streams;
    const std::vector<std::uint32_t>& streamStart;
    const DrawSetup& setup;
};

// Hands a draw to the GPU: a copy of the vertex data it uses, the triangles'
// vertex numbers and everything the program reads. numbers holds three
// vertex numbers per triangle, all from lowest to highest, already checked to
// be in memory.
void drawOnGpu(const GpuDraw& gpu, const std::vector<std::uint32_t>& numbers, std::uint32_t lowest,
               std::uint32_t highest) {
    auto& memory = GameCall::memory();
    auto draw = std::make_shared<game_window::ProgramDraw>();
    draw->instructions = gpu.instructions;
    draw->constants = sharedConstants();
    for (std::size_t stage = 0; stage < kTextureStages; ++stage) {
        draw->textureScaleU[stage] = gpu.setup.uScale[stage];
        draw->textureScaleV[stage] = gpu.setup.vScale[stage];
    }

    // Copy each stream's vertices from lowest to highest. The copy starts at
    // a multiple of 4 bytes, as the GPU reads whole 4-byte words. Worked out
    // for every stream first, so the copy's memory is set aside only once.
    static std::vector<std::uint32_t> streamCopyStart;
    static std::vector<std::uint32_t> streamCopyBytes;
    static std::vector<std::uint32_t> streamCopyOffset;
    streamCopyStart.assign(gpu.streams.size(), 0);
    streamCopyBytes.assign(gpu.streams.size(), 0);
    streamCopyOffset.assign(gpu.streams.size(), 0);
    std::size_t totalBytes = 0;
    for (std::size_t i = 0; i < gpu.streams.size(); ++i) {
        std::uint32_t attributesEnd = 0; // How far into a vertex the attributes reach.
        for (const Attribute& attribute : gpu.attributes) {
            if (attribute.components != 0 && attribute.stream == i) {
                attributesEnd = std::max(attributesEnd, attribute.offset + 16);
            }
        }
        if (attributesEnd == 0) {
            continue;
        }
        const std::uint32_t first = gpu.streamStart[i] + lowest * gpu.streams[i].stride;
        const std::uint32_t copyStart = first & ~3u;
        const std::uint32_t bytes =
            (first - copyStart) + (highest - lowest) * gpu.streams[i].stride + attributesEnd;
        const std::uint32_t paddedBytes = (bytes + 3u) / 4u * 4u + 4u;
        if (!memory.isRangeCommitted(copyStart, paddedBytes)) {
            return;
        }
        streamCopyStart[i] = copyStart;
        streamCopyBytes[i] = paddedBytes;
        streamCopyOffset[i] = static_cast<std::uint32_t>(totalBytes);
        totalBytes += paddedBytes;
    }
    draw->vertexData.resize(totalBytes);
    for (std::size_t i = 0; i < gpu.streams.size(); ++i) {
        if (streamCopyBytes[i] != 0) { // 0 for streams no attribute reads.
            std::memcpy(draw->vertexData.data() + streamCopyOffset[i],
                        memory.hostPointer(streamCopyStart[i]), streamCopyBytes[i]);
        }
    }

    for (std::size_t a = 0; a < vertex_program::kInputCount; ++a) {
        const Attribute& attribute = gpu.attributes[a];
        game_window::ProgramDraw::Attribute& out = draw->attributes[a];
        const vertex_program::Vector& value = state.attributeValues[a];
        out.value = {value.x, value.y, value.z, value.w};
        if (attribute.components == 0) {
            continue;
        }
        const std::size_t stream = attribute.stream;
        const std::uint32_t first = gpu.streamStart[stream] + lowest * gpu.streams[stream].stride;
        out.offset =
            streamCopyOffset[stream] + (first - streamCopyStart[stream]) + attribute.offset;
        out.stride = gpu.streams[stream].stride;
        out.type = attribute.type;
        out.components = attribute.components;
    }

    // The triangles, numbered from the first vertex copied. Triangles with no
    // area (strips use them to join pieces) are left out.
    draw->indices.reserve(numbers.size());
    for (std::size_t corner = 0; corner + 2 < numbers.size(); corner += 3) {
        const std::uint32_t a = numbers[corner];
        const std::uint32_t b = numbers[corner + 1];
        const std::uint32_t c = numbers[corner + 2];
        if (a != b && b != c && a != c) {
            draw->indices.push_back(a - lowest);
            draw->indices.push_back(b - lowest);
            draw->indices.push_back(c - lowest);
        }
    }
    if (!draw->indices.empty()) {
        game_window::drawProgram(gpu.setup.settings, std::move(draw));
    }
}

// Calls work(begin, end) over the items 0 to count - 1, split between the
// processor's cores when there are enough items to be worth it.
template <typename Work> void runInParallel(std::size_t count, Work& work) {
    constexpr std::size_t kItemsPerThread = 2048;
    static const std::size_t cores = std::max(1u, std::thread::hardware_concurrency());
    const std::size_t threads = std::min(cores, count / kItemsPerThread);
    if (threads <= 1) {
        work(std::size_t{0}, count);
        return;
    }
    std::vector<std::thread> helpers;
    const std::size_t share = (count + threads - 1) / threads;
    for (std::size_t t = 1; t < threads; ++t) {
        const std::size_t begin = t * share;
        const std::size_t end = std::min(count, begin + share);
        if (begin < end) {
            helpers.emplace_back([&work, begin, end] { work(begin, end); });
        }
    }
    work(std::size_t{0}, std::min(count, share));
    for (std::thread& helper : helpers) {
        helper.join();
    }
}

// ---- Flat draws that belong to the whole screen ----
//
// Some flat draws (w = 1) are not menus or HUD but part of the view:
// - the sun's glare, and the small square the game tests to see how much of
//   the sun is in view, drawn where the game worked out the sun to be on its
//   own 640 x 480 screen;
// - the full-screen layer the game fades and flashes with (the white-out
//   when looking into the sun, and fades between screens).
// On wide screens the 3D scene is stretched out from the middle (see
// game_window::sceneStretch), so these draws are stretched the same way.
// Otherwise the glare would shine from the wrong place, the test would look
// at the wrong pixels and the fades would only cover the 4:3 middle.

// The game code that makes these draws: it calls the draw functions itself,
// so the return address on the stack tells it apart.
struct GameCode {
    std::uint32_t start;
    std::uint32_t end;
};
constexpr GameCode kSunTest = {0x001000E0, 0x001001E4};  // The visibility test square.
constexpr GameCode kSunGlare = {0x00100B60, 0x00100C09}; // The rays of the glare.
// One call, at the end of the function (0x00104330) that builds a
// 640 x 480 quad.
constexpr GameCode kFullScreenLayer = {0x00104615, 0x00104616};

// The game's stack pointer, at the call to the replaced draw function.
std::uint32_t gameStack() {
    RetrickyRegisters registers{};
    retricky_read_registers(&registers);
    return registers.esp;
}

// True if the draw function was called from one of the given pieces of code.
bool calledFrom(std::initializer_list<GameCode> code) {
    const std::uint32_t returnAddress = GameCall::memory().read32(gameStack());
    for (const GameCode& part : code) {
        if (returnAddress >= part.start && returnAddress < part.end) {
            return true;
        }
    }
    return false;
}

bool drawnForTheWholeScreen() {
    return calledFrom({kSunTest, kSunGlare, kFullScreenLayer});
}

// Changes the viewport constants so that the draw's flat positions come out
// stretched from the middle of the screen, as the 3D scene is.
void stretchLikeTheScene() {
    const float stretch = game_window::sceneStretch();
    const float middle = 320.0f; // The middle of the game's 640 pixels.
    state.constants[kViewportScale].x *= stretch;
    state.constants[kViewportOffset].x =
        (state.constants[kViewportOffset].x - middle) * stretch + middle;
}

// ---- Menus and the race HUD ----
//
// The menus and the race HUD are drawn flat (w = 1) by the game's 2D drawing
// code. Each piece (a line of text, or a picture such as part of a menu
// panel) is drawn by one call of a letter or picture function, which draws
// the piece's parts (one per letter, for text) in a loop over a list. Where
// a piece is is worked out once, from all its parts, so a line of text stays
// together.

constexpr GameCode kLetter = {0x00100C10, 0x00100E9B};  // Draws a line of text.
constexpr GameCode kPicture = {0x001009D0, 0x00100AC0}; // Draws a picture.

// Where a flat draw is on the game's 640 x 480 screen.
struct FlatExtent {
    float left = std::numeric_limits<float>::max();
    float right = std::numeric_limits<float>::lowest();
    float top = std::numeric_limits<float>::max();
    float bottom = std::numeric_limits<float>::lowest();
};

// One piece, and what is done with it.
struct TwoDPiece {
    std::vector<std::uint32_t> parts; // The list entries, in the game's memory.
    bool flat = false;
    FlatExtent extent;
    bool hidden = false;
    float move = 0; // Game pixels to the right (negative: to the left).
    float zoom = 1; // How much larger it is shown, from the middle of the screen.
    // How much smaller (or, above 1, larger) it is shown, from the point
    // (shrinkX, shrinkY).
    float shrink = 1;
    float shrinkX = 0;
    float shrinkY = 0;
    bool inRace = false;
    // A menu panel's edges, carried on to the edges of the screen.
    bool reachLeft = false;
    bool reachRight = false;
    bool reachTop = false;
    bool reachBottom = false;
};
TwoDPiece currentPiece;

// The game's list entries. A letter's entry holds its first vertex at +0x0A
// (16 bits) and always has 4; a picture's holds its vertex count at +8 and
// its first vertex at +0x0C. Both hold the next entry at +4.
constexpr std::uint32_t kNextPart = 4;
constexpr std::uint32_t kLetterFirstVertex = 0x0A;
constexpr std::uint32_t kLetterVertexCount = 4;
constexpr std::uint32_t kPictureVertexCount = 8;
constexpr std::uint32_t kPictureFirstVertex = 0x0C;
constexpr std::uint32_t kMostParts = 512;

// Runs the program on the processor for every vertex of a piece, to find
// where it is. The parts share the stream set for the piece, so the current
// draw's inputs serve them all.
void findWherePieceIs(TwoDPiece& piece, bool letters, const vertex_program::Program& program,
                      const ProgramInputs& draw, const DrawSetup& setup) {
    auto& memory = GameCall::memory();
    vertex_program::Constants constants = state.constants;
    piece.flat = true;
    for (std::uint32_t part : piece.parts) {
        std::uint32_t first = 0;
        std::uint32_t count = kLetterVertexCount;
        if (letters) {
            first = static_cast<std::uint32_t>(
                static_cast<std::int16_t>(memory.read16(part + kLetterFirstVertex)));
        } else {
            count = memory.read32(part + kPictureVertexCount);
            first = memory.read32(part + kPictureFirstVertex);
        }
        if (count > 64) {
            piece.flat = false; // Not a list entry as expected: leave it alone.
            return;
        }
        for (std::uint32_t vertex = first; vertex < first + count; ++vertex) {
            const ShadedVertex shaded = shadeVertexNumber(program, draw, vertex, constants, setup);
            if (shaded.vertex.rhw != 1.0f) {
                piece.flat = false;
                return;
            }
            piece.extent.left = std::min(piece.extent.left, shaded.vertex.x);
            piece.extent.right = std::max(piece.extent.right, shaded.vertex.x);
            piece.extent.top = std::min(piece.extent.top, shaded.vertex.y);
            piece.extent.bottom = std::max(piece.extent.bottom, shaded.vertex.y);
        }
    }
}

// The screen's edge. Between screens the game slides its menu panels just
// past the edge of the part of the picture a TV shows, so on a TV they are
// hidden, but their edges peek in at the top and bottom of a PC screen.
// Pieces lying wholly in this strip, or reaching past the screen's edge
// with little of them inside it, are left out (unless --show-screen-edge is
// given). The menus themselves start below the strip.
constexpr float kScreenEdge = 20.0f; // Game pixels, at the top and at the bottom.
constexpr float kMostShownOfAParkedPiece = 60.0f;

bool inScreenEdge(const FlatExtent& extent) {
    return extent.bottom <= kScreenEdge || extent.top >= 480.0f - kScreenEdge ||
           (extent.top < 0.0f && extent.bottom <= kMostShownOfAParkedPiece) ||
           (extent.bottom > 480.0f && extent.top >= 480.0f - kMostShownOfAParkedPiece);
}

// The race HUD on wide screens. The race's pieces are told apart from the
// menus' by the function that draws the race's 2D layer (0x000DDF30),
// further up the stack. With --hud-aspect wider than 4:3, pieces lying wholly
// in the left third of the screen move left, those wholly in the right third
// move right, and the rest stay, which spreads the HUD out to the shape
// chosen.
//
// The race's menus (pause, or the tips before a race) are drawn after the
// HUD, starting with a wide panel. So once a panel has been drawn in a frame,
// everything after it belongs to the menu and stays in the middle, whole,
// while the HUD drawn before it keeps its wide places. The panel's pictures
// at its left and right edges carry on to the sides of the screen (see
// drawToScreenEdges).

// The return address into 0x000DDF30 from its call to the 2D drawing code.
constexpr std::uint32_t kRaceTwoDLayer = 0x000DE1FA;
// A picture this wide (in game pixels) in the race's 2D layer is a menu panel.
constexpr float kMenuPanelWidth = 200.0f;

struct RaceMenu {
    bool started = false; // A panel has been drawn in this frame.
    FlatExtent panel;     // The panel pictures drawn so far, together.
};
RaceMenu raceMenu;

// The HUD pieces along the top of the screen, this frame and the last. The
// boost bar is drawn as a row of pictures (its ends and middle) with its
// number over them; how far it reaches into the middle changes as it fills.
struct TopOfHud {
    std::vector<FlatExtent> lastFrame;
    std::vector<FlatExtent> thisFrame;
};
TopOfHud topOfHud;

// Called at each Present.
void startRaceMenuFrame() {
    raceMenu = {};
    topOfHud.lastFrame.swap(topOfHud.thisFrame);
    topOfHud.thisFrame.clear();
}

// The piece together with the pieces next to or over it along the top of the
// HUD in the last frame, and those next to them, and so on: the whole boost
// bar, say, for one of its parts.
FlatExtent joinedAlongTheTop(const FlatExtent& extent) {
    constexpr float kTouching = 2.0f; // Game pixels.
    FlatExtent joined = extent;
    bool grew = true;
    while (grew) {
        grew = false;
        for (const FlatExtent& other : topOfHud.lastFrame) {
            const bool touches =
                other.left <= joined.right + kTouching && other.right >= joined.left - kTouching;
            if (touches && (other.left < joined.left || other.right > joined.right)) {
                joined.left = std::min(joined.left, other.left);
                joined.right = std::max(joined.right, other.right);
                grew = true;
            }
        }
    }
    return joined;
}

bool drawnForTheRace() {
    constexpr std::uint32_t kWordsToScan = 64;
    auto& memory = GameCall::memory();
    const std::uint32_t stack = gameStack();
    for (std::uint32_t i = 1; i < kWordsToScan; ++i) {
        const std::uint32_t address = stack + 4 * i;
        if (!memory.isCommitted(address)) {
            break;
        }
        if (memory.read32(address) == kRaceTwoDLayer) {
            return true;
        }
    }
    return false;
}

// Menu panels. The game's menu panels run from x = 30 to 610 and, when in
// place, from y = 22 to 458, leaving a border that a TV does not show. A
// panel picture is carried on to the edges of the screen (the sides of a wide
// screen too), so the menus fill the screen as if made for it. The picture's
// look a little in from its edge is stretched out (see drawToScreenEdges), so
// a bar carries on in its own colours. While a panel slides in or out it
// reaches the sides only.
constexpr float kPanelLeft = 30.0f;
constexpr float kPanelRight = 610.0f;
constexpr float kPanelTop = 22.0f;
constexpr float kPanelBottom = 458.0f;
constexpr float kPanelEdgeTolerance = 1.0f;

// A TV shows a little less than the whole picture, so the game's menus left
// a border round their panels. Shown this much larger, the panels reach the
// top and bottom of the screen, as they did on a TV (unless --full-menus).
constexpr float kMenuZoomLikeTv = 480.0f / (kPanelBottom - kPanelTop);

// The bottom panel of the menus holds, under a line across it at y = 392,
// the list of buttons at the right (select, previous, options) and, at the
// left, the description of what is picked or a rider's stats. They start a
// little above the line. Shown larger like a TV, they crowd it, so they are
// shown at 75%, the button list from its bottom right corner and the rest
// from the panel's bottom left, so they fit under the line and keep lined
// up with each other.
constexpr float kBottomPanelShrink = 0.75f;
constexpr float kBottomPanelInnerBottom = 456.0f;
// The button list: lines of text starting at x = 506 or more, and button
// pictures ending at 591, from y = 378.
constexpr FlatExtent kButtonList = {495.0f, 600.0f, 370.0f, 450.0f};
constexpr float kButtonListRight = 591.0f;
constexpr float kButtonListLineHeight = 25.0f;
// The description and stats: text and bars from y = 384, starting at x = 83
// or more. Text there always shrinks, even a long line; pictures 200 or more
// wide are the panel itself and stay as they are.
constexpr FlatExtent kBottomLeft = {40.0f, 495.0f, 380.0f, 452.0f};
constexpr float kBottomLeftEdge = 60.0f;
constexpr float kWidestBottomPiece = 200.0f;

bool inside(const FlatExtent& extent, const FlatExtent& box) {
    return extent.left >= box.left && extent.right <= box.right && extent.top >= box.top &&
           extent.bottom <= box.bottom;
}

// Shows the piece smaller if it lies in the bottom panel (see above).
void shrinkIfInBottomPanel(TwoDPiece& piece, bool letters) {
    const FlatExtent& extent = piece.extent;
    if (inside(extent, kButtonList) && extent.bottom - extent.top <= kButtonListLineHeight) {
        piece.shrink = kBottomPanelShrink;
        piece.shrinkX = kButtonListRight;
        piece.shrinkY = kBottomPanelInnerBottom;
    } else if (inside(extent, kBottomLeft) &&
               (letters || extent.right - extent.left < kWidestBottomPiece)) {
        piece.shrink = kBottomPanelShrink;
        piece.shrinkX = kBottomLeftEdge;
        piece.shrinkY = kBottomPanelInnerBottom;
    }
}

// Makes a flat draw larger (or smaller) by the given amount, from the given
// point of the game's 640 x 480 screen, through the viewport constants it is
// placed with.
void zoomFrom(float zoom, float x, float y) {
    vertex_program::Vector& scale = state.constants[kViewportScale];
    vertex_program::Vector& offset = state.constants[kViewportOffset];
    scale.x *= zoom;
    scale.y *= zoom;
    offset.x = (offset.x - x) * zoom + x;
    offset.y = (offset.y - y) * zoom + y;
}

void zoomFromTheMiddle(float zoom) {
    zoomFrom(zoom, 320.0f, 240.0f);
}

// Plain (untextured) pictures may sit a few pixels off the panel's edge and
// still reach out: the course screen (the yellow one shown while a race
// loads) draws its dark border as a drop shadow, 7 pixels right of and below
// the shapes it follows, so it starts at x = 37 and can end at 617.
constexpr float kShadowOffset = 8.0f;

void reachScreenEdgesIfPanel(TwoDPiece& piece) {
    const FlatExtent& extent = piece.extent;
    auto near = [](float a, float b) { return std::abs(a - b) <= kPanelEdgeTolerance; };
    const bool plain = state.textures[0] == 0;
    // How far off the panel's edge a piece may start and still reach out.
    const float mostOff = plain ? kShadowOffset : kPanelEdgeTolerance;
    auto atEdge = [mostOff](float off) { return std::abs(off) <= mostOff; };
    piece.reachLeft = atEdge(extent.left - kPanelLeft);
    piece.reachRight = atEdge(kPanelRight - extent.right);
    const bool panel = piece.reachLeft || piece.reachRight;
    piece.reachTop = panel && near(extent.top, kPanelTop);
    piece.reachBottom = panel && near(extent.bottom, kPanelBottom);
}

// Decides what is done with a piece: left out, moved or left alone.
void decideForPiece(TwoDPiece& piece, bool letters) {
    if (!piece.flat) {
        return;
    }
    const FlatExtent& extent = piece.extent;
    if (game_window::screenEdgeHidden() && inScreenEdge(extent)) {
        piece.hidden = true;
        return;
    }
    if (!drawnForTheRace()) {
        if (!letters) {
            reachScreenEdgesIfPanel(piece);
        }
        if (game_window::menusCroppedLikeTv()) {
            piece.zoom = kMenuZoomLikeTv;
            shrinkIfInBottomPanel(piece, letters);
        }
        return;
    }

    // The race.
    piece.inRace = true;
    if (!letters && extent.right - extent.left >= kMenuPanelWidth) {
        FlatExtent& panel = raceMenu.panel;
        raceMenu.started = true;
        panel.left = std::min(panel.left, extent.left);
        panel.right = std::max(panel.right, extent.right);
        panel.top = std::min(panel.top, extent.top);
        panel.bottom = std::max(panel.bottom, extent.bottom);
    }
    if (raceMenu.started) {
        // Part of the menu.
        if (!letters) {
            auto near = [](float a, float b) { return std::abs(a - b) <= kPanelEdgeTolerance; };
            piece.reachLeft = near(extent.left, raceMenu.panel.left);
            piece.reachRight = near(extent.right, raceMenu.panel.right);
        }
        return;
    }
    // The HUD goes by thirds: the speed and time go left, the Tricky meter
    // right, and the trick names in the middle stay. Along the top of the
    // screen pieces that touch go together, so the boost bar, which can reach
    // well into the middle, goes right as a whole, with the score beside it,
    // and the place (2nd / 6) goes left.
    constexpr float kThird = 640.0f / 3;
    constexpr float kTopOfScreen = 120.0f;
    int side = 0; // -1 left, 0 middle, 1 right.
    if (extent.bottom <= kTopOfScreen) {
        topOfHud.thisFrame.push_back(extent);
        const FlatExtent joined = joinedAlongTheTop(extent);
        if (joined.right <= kThird) {
            side = -1;
        } else if (joined.right >= 2 * kThird) {
            side = 1;
        }
    } else if (extent.right <= kThird) {
        side = -1;
    } else if (extent.left >= 2 * kThird) {
        side = 1;
    }
    piece.move = static_cast<float>(side) * std::max(game_window::hudMove(), 0.0f);

    // A larger or smaller HUD grows from the corner or edge of the screen it
    // sits at, so each piece keeps its place beside the others there.
    if (game_window::hudSize() != 1.0f) {
        const float middleY = (extent.top + extent.bottom) / 2;
        piece.shrink = game_window::hudSize();
        piece.shrinkX = 320.0f + static_cast<float>(side) * 320.0f;
        if (middleY < 160.0f) {
            piece.shrinkY = 0.0f;
        } else if (middleY > 320.0f) {
            piece.shrinkY = 480.0f;
        } else {
            piece.shrinkY = 240.0f;
        }
    }
}

// For a draw made by the letter or picture function: returns its piece, or
// nullptr if it is to be left out, and moves it if it belongs to the race
// HUD.
const TwoDPiece* placeTwoDPart(const vertex_program::Program& program, const ProgramInputs& draw,
                               const DrawSetup& setup) {
    RetrickyRegisters registers{};
    retricky_read_registers(&registers);
    const bool letters = calledFrom({kLetter});
    // The letter function keeps the piece in edi and the part in esi; the
    // picture function keeps the part in edi.
    const std::uint32_t part = letters ? registers.esi : registers.edi;
    const auto& parts = currentPiece.parts;
    if (std::find(parts.begin(), parts.end(), part) == parts.end()) {
        // A new piece, starting at this part.
        currentPiece = {};
        auto& memory = GameCall::memory();
        for (std::uint32_t entry = letters ? registers.edi : part;
             entry != 0 && currentPiece.parts.size() < kMostParts;
             entry = memory.read32(entry + kNextPart)) {
            if (!memory.isRangeCommitted(entry, 0x10)) {
                break;
            }
            currentPiece.parts.push_back(entry);
        }
        findWherePieceIs(currentPiece, letters, program, draw, setup);
        decideForPiece(currentPiece, letters);
    }
    if (currentPiece.hidden) {
        return nullptr;
    }
    if (currentPiece.shrink != 1.0f) {
        zoomFrom(currentPiece.shrink, currentPiece.shrinkX, currentPiece.shrinkY);
    }
    if (currentPiece.zoom != 1.0f) {
        zoomFromTheMiddle(currentPiece.zoom);
    }
    state.constants[kViewportOffset].x += currentPiece.move;
    return &currentPiece;
}

// Draws, for a menu panel picture that reaches out to the screen's edges (see
// reachScreenEdgesIfPanel), the area between the picture and those edges.
// Beyond its left or right edge the area shows the picture's column a little
// in from that edge (past the thin frame some pictures have there, or in the
// race the rounded ends of the bars), and above or below it the row a little
// in, so a bar carries on in its own colours. Only the parts of the picture
// lying at the panel's edges reach out. Pictures are rectangles: two corners
// at the top and two at the bottom.
void drawToScreenEdges(const TwoDPiece& piece, const vertex_program::Program& program,
                       const ProgramInputs& inputs, const std::vector<std::uint32_t>& numbers,
                       const DrawSetup& setup) {
    if (!piece.reachLeft && !piece.reachRight) {
        return;
    }
    const float lookInFromEdge = piece.inRace ? 24.0f : 6.0f; // Game pixels.
    std::vector<std::uint32_t> vertices = numbers;
    std::sort(vertices.begin(), vertices.end());
    vertices.erase(std::unique(vertices.begin(), vertices.end()), vertices.end());
    if (vertices.size() != 4) {
        return;
    }
    vertex_program::Constants constants = state.constants;
    std::vector<game_window::Vertex> corners;
    for (std::uint32_t number : vertices) {
        corners.push_back(shadeVertexNumber(program, inputs, number, constants, setup).vertex);
    }
    // Top two corners first, each pair left then right.
    std::sort(corners.begin(), corners.end(),
              [](const game_window::Vertex& a, const game_window::Vertex& b) { return a.y < b.y; });
    for (std::size_t row : {std::size_t{0}, std::size_t{2}}) {
        if (corners[row].x > corners[row + 1].x) {
            std::swap(corners[row], corners[row + 1]);
        }
    }
    const game_window::Vertex& topLeft = corners[0];
    const game_window::Vertex& topRight = corners[1];
    const game_window::Vertex& bottomLeft = corners[2];
    const game_window::Vertex& bottomRight = corners[3];
    const float left = topLeft.x;
    const float right = topRight.x;
    const float top = topLeft.y;
    const float bottom = bottomLeft.y;
    if (right - left <= 2 * lookInFromEdge || bottom - top <= 0) {
        return;
    }

    // The piece's edges where it is shown (the corners above are), and
    // whether this part lies at them.
    auto shownX = [&piece](float x) { return (x - 320.0f) * piece.zoom + 320.0f + piece.move; };
    auto shownY = [&piece](float y) { return (y - 240.0f) * piece.zoom + 240.0f; };
    auto near = [](float a, float b) { return std::abs(a - b) <= kPanelEdgeTolerance; };
    const bool toLeft = piece.reachLeft && near(left, shownX(piece.extent.left));
    const bool toRight = piece.reachRight && near(right, shownX(piece.extent.right));
    const bool toTop = piece.reachTop && near(top, shownY(piece.extent.top));
    const bool toBottom = piece.reachBottom && near(bottom, shownY(piece.extent.bottom));

    // The look of the picture at a point, given as fractions of the way
    // across (from left to right) and down (from top to bottom).
    auto pictureAt = [&](float across, float down, float x, float y) {
        auto mix = [](float a, float b, float fraction) { return a + (b - a) * fraction; };
        game_window::Vertex point = (across < 0.5f) == (down < 0.5f)
                                        ? (down < 0.5f ? topLeft : bottomRight)
                                        : (down < 0.5f ? topRight : bottomLeft);
        point.x = x;
        point.y = y;
        for (std::uint32_t stage = 0; stage < kTextureStages; ++stage) {
            for (float game_window::TextureCoordinates::*coordinate :
                 {&game_window::TextureCoordinates::u, &game_window::TextureCoordinates::v}) {
                const float atTop = mix(topLeft.texture[stage].*coordinate,
                                        topRight.texture[stage].*coordinate, across);
                const float atBottom = mix(bottomLeft.texture[stage].*coordinate,
                                           bottomRight.texture[stage].*coordinate, across);
                point.texture[stage].*coordinate = mix(atTop, atBottom, down);
            }
        }
        return point;
    };
    // Where on the picture a point of the screen takes its look from, for a
    // point of the area in the given column and row (see below).
    const float lookAcross = lookInFromEdge / (right - left);
    const float lookDown = std::min(lookInFromEdge / (bottom - top), 0.5f);
    auto pointAt = [&](int column, int row, float x, float y) {
        const float across = column == 0   ? lookAcross
                             : column == 2 ? 1.0f - lookAcross
                                           : (x - left) / (right - left);
        const float down = row == 0   ? lookDown
                           : row == 2 ? 1.0f - lookDown
                                      : (y - top) / (bottom - top);
        return pictureAt(across, down, x, y);
    };

    // The screen around the picture in three columns and three rows; the
    // middle one is the picture itself. On solid menu panels (textured and
    // not faded) the areas reach a little over the picture's edge, covering
    // the light bevel along it, which would otherwise show as a line.
    // See-through pictures, such as the dark shade over a menu's background or
    // the race's menus, would show darker where drawn over, so there the
    // areas meet the edge exactly.
    constexpr std::uint32_t kOpaque = 0xFF;
    const bool solid = !piece.inRace && setup.settings.textures[0] != nullptr &&
                       (topLeft.colour >> 24) == kOpaque && (bottomRight.colour >> 24) == kOpaque;
    const float overEdge = solid ? 2.0f : 0.0f; // Game pixels.
    const float margin = game_window::sideMargin();
    const float columns[4] = {-margin, toLeft ? left + overEdge : left,
                              toRight ? right - overEdge : right, 640.0f + margin};
    const float rows[4] = {0.0f, toTop ? top + overEdge : top,
                           toBottom ? bottom - overEdge : bottom, 480.0f};

    // The race menu's bars (the pictures above and below its dark band) have
    // a dark see-through strip outside their yellow line. Beside the menu
    // only the yellow line and what is inside it carry on, so the sides show
    // a clean line over the race. The line starts 58% of the way down the
    // top bar, and ends 52% of the way down the bottom one.
    constexpr float kBarHeight = 40.0f;
    constexpr float kTopBarLineStarts = 0.58f;
    constexpr float kBottomBarLineEnds = 0.52f;
    float sideTop = top;
    float sideBottom = bottom;
    if (piece.inRace && setup.settings.textures[0] != nullptr && bottom - top <= kBarHeight) {
        const float menuMiddle = (raceMenu.panel.top + raceMenu.panel.bottom) / 2;
        if ((top + bottom) / 2 < menuMiddle) {
            sideTop = top + (bottom - top) * kTopBarLineStarts;
        } else {
            sideBottom = top + (bottom - top) * kBottomBarLineEnds;
        }
    }
    const bool columnUsed[3] = {toLeft, true, toRight};
    const bool rowUsed[3] = {toTop, true, toBottom};
    std::vector<game_window::Vertex> triangles;
    for (int column = 0; column < 3; ++column) {
        for (int row = 0; row < 3; ++row) {
            const bool picture = column == 1 && row == 1;
            if (picture || !columnUsed[column] || !rowUsed[row] ||
                columns[column + 1] <= columns[column] || rows[row + 1] <= rows[row]) {
                continue;
            }
            float areaTop = rows[row];
            float areaBottom = rows[row + 1];
            if (row == 1 && column != 1) {
                areaTop = sideTop;
                areaBottom = sideBottom;
            }
            const game_window::Vertex a = pointAt(column, row, columns[column], areaTop);
            const game_window::Vertex b = pointAt(column, row, columns[column + 1], areaTop);
            const game_window::Vertex c = pointAt(column, row, columns[column], areaBottom);
            const game_window::Vertex d = pointAt(column, row, columns[column + 1], areaBottom);
            triangles.insert(triangles.end(), {a, b, c, b, d, c});
        }
    }
    if (triangles.empty()) {
        return;
    }
    game_window::DrawSettings settings = setup.settings;
    settings.fog = {};
    settings.states.cullMode = game_window::RenderStates::kDrawBothSides;
    game_window::drawTriangles(settings, std::move(triangles));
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
    const CachedProgram* cachedProgram = shaderProgram(handle);
    if (cachedProgram == nullptr) {
        return false;
    }
    const vertex_program::Program* program = &cachedProgram->program;

    const std::uint32_t object = handle - 1;
    std::array<Attribute, vertex_program::kInputCount> attributes;
    std::uint32_t streamsUsed = 0;
    const std::uint32_t attributeTable = object + kShaderAttributes;
    if (!memory.isRangeCommitted(attributeTable,
                                 vertex_program::kInputCount * kShaderAttributeSize)) {
        return false;
    }
    for (std::uint32_t i = 0; i < vertex_program::kInputCount; ++i) {
        // Each entry: stream, offset, format.
        std::uint32_t entry[3];
        std::memcpy(entry, memory.hostPointer(attributeTable + i * kShaderAttributeSize),
                    sizeof(entry));
        attributes[i] = {entry[0], entry[1], entry[2] & 0xF, (entry[2] >> 4) & 0xF};
        if (attributes[i].components != 0) {
            streamsUsed = std::max(streamsUsed, attributes[i].stream + 1);
        }
    }

    // The streams: those given with SetVertexShaderInput, else those set
    // with SetStreamSource. This list and the ones below are kept between
    // draws so that their memory is reused; only one game thread draws at a
    // time.
    static std::vector<Stream> streams;
    streams = state.streams;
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
    static std::vector<std::uint32_t> streamStart;
    streamStart.assign(streams.size(), 0);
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

    DrawSetup setup = currentDrawSetup();

    // The vertices the triangles use. Each is run once, however many
    // triangles use it.
    static std::vector<std::uint32_t> numbers;
    triangleOrder(primitive, count, numbers);
    std::uint32_t lowest = 0xFFFFFFFFu;
    std::uint32_t highest = 0;
    for (std::uint32_t& number : numbers) {
        number = vertexAt(number); // From a position in the draw to a vertex number.
        lowest = std::min(lowest, number);
        highest = std::max(highest, number);
    }
    if (numbers.empty()) {
        return true;
    }

    // Check once that every stream holds all the vertices used, so each
    // attribute can then be read straight from memory.
    constexpr std::uint32_t kLargestAttribute = 16;
    for (std::size_t i = 0; i < streams.size(); ++i) {
        const std::uint32_t first = streamStart[i] + lowest * streams[i].stride;
        const std::uint32_t size =
            (highest - lowest) * streams[i].stride + streams[i].stride + kLargestAttribute + 256;
        if (!memory.isRangeCommitted(first, size)) {
            return false;
        }
    }

    logProgramDrawIfFlat(*program, {attributes, streams, streamStart}, numbers, setup);

    if (visibilityTest.open) {
        addVisiblePixels(*program, {attributes, streams, streamStart}, numbers, setup);
        game_window::VisibilityTest& test = setup.settings.visibilityTest;
        test.active = true;
        test.number = visibilityTest.serial;
        test.left = visibilityTest.left;
        test.top = visibilityTest.top;
        test.right = visibilityTest.right;
        test.bottom = visibilityTest.bottom;
    }
    // After the visibility test above, which works in the game's own
    // (squeezed) pixels: the window stretches its box itself.
    const TwoDPiece* piece = nullptr;
    if (game_window::sceneStretch() != 1.0f && drawnForTheWholeScreen()) {
        stretchLikeTheScene();
    } else if ((game_window::screenEdgeHidden() || game_window::sideMargin() > 0.0f) &&
               calledFrom({kLetter, kPicture})) {
        piece = placeTwoDPart(*program, {attributes, streams, streamStart}, setup);
        if (piece == nullptr) {
            return true; // Left out.
        }
    }

    if (game_window::gpuRunsVertexPrograms() && !program->writesConstants()) {
        GpuDraw draw{cachedProgram->instructionWords, attributes, streams, streamStart, setup};
        drawOnGpu(draw, numbers, lowest, highest);
        if (piece != nullptr) {
            drawToScreenEdges(*piece, *program, {attributes, streams, streamStart}, numbers, setup);
        }
        ++timeSpent.gpuProgramDraws;
        return true;
    }

    // Each vertex used, once, in number order. A draw often uses a few vertices of a
    // large buffer, so this list is kept rather than a table of every number
    // from the lowest to the highest.
    std::vector<std::uint32_t> toShade = numbers;
    std::sort(toShade.begin(), toShade.end());
    toShade.erase(std::unique(toShade.begin(), toShade.end()), toShade.end());
    ++timeSpent.processorProgramDraws;
    timeSpent.processorVertices += toShade.size();
    auto slotOf = [&toShade](std::uint32_t number) {
        return static_cast<std::size_t>(std::lower_bound(toShade.begin(), toShade.end(), number) -
                                        toShade.begin());
    };

    // Reads a vertex's attributes from its streams into inputs.
    auto readInputs = [&](std::uint32_t number, auto&& setInput) {
        for (std::uint32_t a = 0; a < vertex_program::kInputCount; ++a) {
            const Attribute& attribute = attributes[a];
            if (attribute.components != 0) {
                const std::uint32_t address = streamStart[attribute.stream] +
                                              number * streams[attribute.stream].stride +
                                              attribute.offset;
                setInput(a, readAttribute(attribute, memory.hostPointer(address)));
            }
        }
    };

    std::vector<ShadedVertex> shaded(toShade.size());
    auto shadeRange = [&](std::size_t begin, std::size_t end) {
        if (program->writesConstants()) {
            // One vertex at a time, as each can change what the next reads.
            vertex_program::Constants constants = state.constants;
            vertex_program::Inputs inputs;
            for (std::size_t i = begin; i < end; ++i) {
                inputs = state.attributeValues;
                readInputs(toShade[i],
                           [&](std::uint32_t input, const vertex_program::Vector& value) {
                               inputs[input] = value;
                           });
                shaded[i] = shadeVertex(*program, inputs, constants, setup);
            }
            return;
        }

        // Groups of vertices together (see vertex_program.h). The group
        // registers are large, so each thread keeps one set.
        static thread_local auto inputs = std::make_unique<vertex_program::GroupInputs>();
        static thread_local auto outputs = std::make_unique<vertex_program::GroupOutputs>();
        for (std::size_t first = begin; first < end; first += vertex_program::kGroupSize) {
            const std::size_t groupSize =
                std::min<std::size_t>(vertex_program::kGroupSize, end - first);
            for (std::size_t input = 0; input < vertex_program::kInputCount; ++input) {
                if (attributes[input].components == 0) {
                    // The same for every vertex: set with SetVertexData4f.
                    for (std::size_t lane = 0; lane < groupSize; ++lane) {
                        setLane((*inputs)[input], lane, state.attributeValues[input]);
                    }
                }
            }
            for (std::size_t lane = 0; lane < groupSize; ++lane) {
                readInputs(toShade[first + lane],
                           [&](std::uint32_t input, const vertex_program::Vector& value) {
                               setLane((*inputs)[input], lane, value);
                           });
            }
            for (std::size_t output = 0; output < vertex_program::kOutputCount; ++output) {
                const vertex_program::Vector value = defaultOutput(output);
                for (std::size_t lane = 0; lane < groupSize; ++lane) {
                    setLane((*outputs)[output], lane, value);
                }
            }

            program->runGroup(groupSize, *inputs, state.constants, *outputs);

            for (std::size_t lane = 0; lane < groupSize; ++lane) {
                shaded[first + lane] = finishGroupVertex(*outputs, lane, setup);
            }
        }
    };
    runInParallel(toShade.size(), shadeRange);

    std::vector<game_window::Vertex> triangles;
    triangles.reserve(numbers.size());
    for (std::size_t corner = 0; corner + 2 < numbers.size(); corner += 3) {
        // Strips often join pieces with triangles that have no area (two
        // corners the same vertex); they draw nothing, so are left out.
        if (numbers[corner] == numbers[corner + 1] || numbers[corner + 1] == numbers[corner + 2] ||
            numbers[corner] == numbers[corner + 2]) {
            continue;
        }
        const ShadedVertex& first = shaded[slotOf(numbers[corner])];
        const ShadedVertex& second = shaded[slotOf(numbers[corner + 1])];
        const ShadedVertex& third = shaded[slotOf(numbers[corner + 2])];
        if (first.inFront && second.inFront && third.inFront) {
            triangles.insert(triangles.end(), {first.vertex, second.vertex, third.vertex});
        }
    }
    // Vertices worked out on the processor carry no fog distance yet, so
    // these draws have no fog.
    game_window::DrawSettings settings = setup.settings;
    settings.fog = {};
    game_window::drawTriangles(settings, std::move(triangles));
    if (piece != nullptr) {
        drawToScreenEdges(*piece, *program, {attributes, streams, streamStart}, numbers, setup);
    }
    return true;
}

// Draws one draw call: through the vertex shader's program if the game made
// one (an odd handle), else as screen-space vertices.
template <typename VertexNumber>
void drawVertices(std::uint32_t primitive, std::uint32_t count, VertexNumber vertexAt) {
    Timer timer(timeSpent.drawing);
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
    const std::uint64_t frames = presentCount - framesAtStart;
    const double framesPerSecond = static_cast<double>(frames) / seconds;
    // Average milliseconds per frame, to show where a slow frame's time goes.
    auto perFrame = [frames](std::chrono::steady_clock::duration total) {
        const double milliseconds = std::chrono::duration<double, std::milli>(total).count();
        char text[32];
        std::snprintf(text, sizeof(text), "%.1f",
                      milliseconds / static_cast<double>(std::max<std::uint64_t>(frames, 1)));
        return std::string(text);
    };
    auto milliseconds = [](std::chrono::steady_clock::duration time) {
        char text[32];
        std::snprintf(text, sizeof(text), "%.1f",
                      std::chrono::duration<double, std::milli>(time).count());
        return std::string(text);
    };
    auto perFrameCount = [frames](std::uint64_t total) {
        return std::to_string(total / std::max<std::uint64_t>(frames, 1));
    };
    retricky::core::logInfo(
        "direct3d",
        "Frame " + std::to_string(presentCount) + ", " +
            std::to_string(static_cast<int>(framesPerSecond)) +
            " frames a second (ms per frame: drawing " + perFrame(timeSpent.drawing) +
            ", of which textures " + perFrame(timeSpent.textures) +
            ", waiting for the next frame " + perFrame(timeSpent.waiting) +
            "). Vertex programs per frame: " + perFrameCount(timeSpent.gpuProgramDraws) +
            " on the GPU, " + perFrameCount(timeSpent.processorProgramDraws) +
            " on the processor (" + perFrameCount(timeSpent.processorVertices) +
            " vertices). Longest frame " + milliseconds(timeSpent.longestFrame) + " ms. " +
            std::to_string(texturesWithMipLevels) + " of " + std::to_string(texturesDecoded) +
            " textures so far have mip levels");
    timeSpent = {};
    intervalStart = now;
    framesAtStart = presentCount;
}

// ---- Slow frames ----

// A frame that takes at least this long between two Presents is logged with
// where its time went, to find the cause of stutters. Loading screens are
// slow on purpose, so only the first kMostSlowFramesLogged are logged.
constexpr auto kSlowFrame = std::chrono::milliseconds(50);
constexpr int kMostSlowFramesLogged = 300;

// The totals at the end of the last Present.
struct FrameStart {
    std::chrono::steady_clock::time_point at = std::chrono::steady_clock::now();
    std::chrono::steady_clock::duration drawing{};
    std::chrono::steady_clock::duration textures{};
    retricky::kernel::CpuWaits waits; // Of the thread below.
    std::thread::id thread;
};
FrameStart frameStart;

void startFrameTiming() {
    frameStart.at = std::chrono::steady_clock::now();
    frameStart.drawing = timeSpent.drawing;
    frameStart.textures = timeSpent.textures;
    frameStart.waits = retricky::kernel::cpuWaitsOfThisThread();
    frameStart.thread = std::this_thread::get_id();
    retricky::kernel::takeLongestCpuHold(); // Starts the frame's count afresh.
}

// Called at the start of Present: logs the frame if it was slow.
void endFrameTiming() {
    using std::chrono::steady_clock;
    const steady_clock::duration frameTime = steady_clock::now() - frameStart.at;
    timeSpent.longestFrame = std::max(timeSpent.longestFrame, frameTime);
    const std::string longestHold = retricky::kernel::takeLongestCpuHold();
    static int slowFramesLogged = 0;
    // The waits are counted per thread, so a frame started on another thread
    // cannot be split up.
    if (frameTime < kSlowFrame || slowFramesLogged >= kMostSlowFramesLogged ||
        frameStart.thread != std::this_thread::get_id()) {
        return;
    }
    ++slowFramesLogged;
    const retricky::kernel::CpuWaits waits = retricky::kernel::cpuWaitsOfThisThread();
    auto milliseconds = [](steady_clock::duration time) {
        char text[32];
        std::snprintf(text, sizeof(text), "%.1f",
                      std::chrono::duration<double, std::milli>(time).count());
        return std::string(text);
    };
    std::string text =
        "Slow frame " + std::to_string(presentCount) + ": " + milliseconds(frameTime) +
        " ms (drawing " + milliseconds(timeSpent.drawing - frameStart.drawing) +
        ", of which textures " + milliseconds(timeSpent.textures - frameStart.textures) +
        "; without the CPU " + milliseconds(waits.withoutCpu - frameStart.waits.withoutCpu) +
        ", of which waiting for its turn " +
        milliseconds(waits.waitingForTurn - frameStart.waits.waitingForTurn) +
        "; the rest is game code and kernel calls)";
    if (!longestHold.empty()) {
        text += ". Longest another thread was kept waiting: " + longestHold;
    }
    retricky::core::logInfo("direct3d", text);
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
    ++state.renderStateChanges;
    call.finish(0);
}

// SetRenderState_CullMode(value): 0 draws both sides of every triangle;
// 0x900 (clockwise) or 0x901 (counter-clockwise) skips the triangles whose
// corners go round that way on the screen. Whichever way the game says
// triangles face, the chip ends up skipping exactly those. Direct3D keeps
// its own copy of the value, which the game may read back.
void replaced_SetRenderState_CullMode(void) {
    GameCall call;
    const std::uint32_t value = call.argument(0);
    if (value == game_window::RenderStates::kCullClockwise ||
        value == game_window::RenderStates::kCullCounterClockwise) {
        state.cullMode = value;
    } else {
        state.cullMode = game_window::RenderStates::kDrawBothSides;
    }
    call.memory().write32(kCullModeCopy, value);
    ++state.renderStateChanges;
    call.finish(1);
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
    ++state.renderStateChanges;
    call.finish(1);
}
// SetRenderState_StencilEnable(value).
void replaced_SetRenderState_StencilEnable(void) {
    GameCall call;
    state.stencilTest = call.argument(0) != 0;
    ++state.renderStateChanges;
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
    endFrameTiming();
    logFrameRate();
    {
        // Waiting for the next frame's time; loading and sound go on meanwhile.
        retricky::kernel::OtherGameThreadsMayRun meanwhile;
        Timer timer(timeSpent.waiting);
        game_window::present();
    }
    ++presentCount;
    startOrEndFlatDrawLog();
    startRaceMenuFrame();
    currentPiece = {};
    game_cheats::applyEachFrame();
    startFrameTiming();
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
// SetGammaRamp(flags, ramp): the ramp is 256 bytes each of red, green and
// blue. The game uses it to brighten the whole picture (game function
// 0x000FE4F0 makes a straight line, brightness x (1.25 x setting + 0.25)).
void replaced_SetGammaRamp(void) {
    GameCall call;
    const std::uint32_t ramp = call.argument(1);
    auto& memory = GameCall::memory();
    game_window::GammaRamp values;
    if (memory.isRangeCommitted(ramp, values.size())) {
        std::memcpy(values.data(), memory.hostPointer(ramp), values.size());
        game_window::setGammaRamp(values);

        // Logs the first few different ramps, by what a middle grey becomes.
        static game_window::GammaRamp lastLogged = {};
        static int logged = 0;
        constexpr int kMostLogged = 20;
        constexpr std::size_t kGreen = 256;
        constexpr std::size_t kBlue = 512;
        if (values != lastLogged && logged < kMostLogged) {
            lastLogged = values;
            ++logged;
            char line[120];
            std::snprintf(line, sizeof(line),
                          "Gamma ramp: brightness 100 shows as %u red, %u green, %u blue",
                          values[100], values[kGreen + 100], values[kBlue + 100]);
            retricky::core::logInfo("direct3d", line);
        }
    }
    call.finish(2);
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
// BeginVisibilityTest(): starts counting the pixels drawn (see Visibility
// tests above).
void replaced_BeginVisibilityTest(void) {
    GameCall call;
    visibilityTest = VisibilityTest{};
    visibilityTest.open = true;
    visibilityTest.serial = ++lastVisibilityTestSerial;
    // An empty box, widened by each draw.
    visibilityTest.left = visibilityTest.top = 1e9f;
    visibilityTest.right = visibilityTest.bottom = -1e9f;
    call.finish(0);
}
// EndVisibilityTest(index): keeps the test under the game's number for it.
void replaced_EndVisibilityTest(void) {
    GameCall call;
    std::vector<FinishedVisibilityTest>& tests = visibilityResults[call.argument(0)];
    tests.push_back(
        {visibilityTest.serial, static_cast<std::uint32_t>(visibilityTest.pixels + 0.5)});
    if (tests.size() > kTestsKeptPerNumber) {
        tests.erase(tests.begin());
    }
    visibilityTest.open = false;
    call.finish(1);
}
// The pixel count to give the game for one of its numbers: that of the
// newest test the window has counted, or else the newest test's area on
// the screen.
std::uint32_t visibilityTestResult(std::uint32_t index) {
    // The game's only visibility tests are for the sun: the more of it can be
    // seen, the brighter its glare. With the glare off, none of it can.
    if (!game_window::sunGlareShown()) {
        return 0;
    }
    auto found = visibilityResults.find(index);
    if (found == visibilityResults.end() || found->second.empty()) {
        return 0;
    }
    const std::vector<FinishedVisibilityTest>& tests = found->second;
    for (auto test = tests.rbegin(); test != tests.rend(); ++test) {
        const std::int64_t counted = game_window::visibilityTestPixels(test->serial);
        if (counted >= 0) {
            return static_cast<std::uint32_t>(counted);
        }
    }
    return tests.back().pixelsOnScreen;
}
// GetVisibilityTestResult(index, pixel count out, time stamp out): the
// result is always ready at once (see visibilityTestResult), as the game
// waits for it in a loop. The original read it from memory the graphics chip
// writes, which nothing writes in ReTricky.
void replaced_GetVisibilityTestResult(void) {
    GameCall call;
    auto& memory = call.memory();
    const std::uint32_t index = call.argument(0);
    const std::uint32_t pixelsOut = call.argument(1);
    const std::uint32_t timeStampOut = call.argument(2);
    const std::uint32_t pixels = visibilityTestResult(index);
    if (pixelsOut != 0) {
        memory.write32(pixelsOut, pixels);
    }
    if (timeStampOut != 0) {
        memory.write32(timeStampOut, 0);
        memory.write32(timeStampOut + 4, 0);
    }
    call.finish(3, 0);
}
// DrawVertices(primitive type, start vertex, vertex count).
void replaced_DrawVertices(void) {
    GameCall call;
    noteNotDrawnYet("DrawVertices");
    ++flatDrawLog.drawCalls;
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
    ++flatDrawLog.drawCalls;
    const std::uint32_t indices = call.argument(2);
    const std::uint32_t count = call.argument(1);
    describeDraw("DrawIndexedVertices", call.argument(0), 0, count, indices);
    // The indices are 16-bit vertex numbers. Checked once here, then read
    // straight from memory.
    auto& memory = GameCall::memory();
    if (memory.isRangeCommitted(indices, 2 * count)) {
        const std::byte* indexData = memory.hostPointer(indices);
        auto vertexAt = [indexData](std::uint32_t index) {
            std::uint16_t number;
            std::memcpy(&number, indexData + 2 * index, sizeof(number));
            return static_cast<std::uint32_t>(number);
        };
        drawVertices(call.argument(0), count, vertexAt);
    }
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
