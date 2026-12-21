// Draws frames with the SDL3 GPU API (Vulkan, Direct3D 12 or Metal, whichever
// the PC has), with a depth buffer. See frame_drawer.h.
//
// Each frame is drawn into a picture of its own (the "game picture", 4:3, at
// a multiple of 640 x 480 that suits the window), which is then copied into
// the window with black bars at the sides or top.
//
// The shaders are in game/shaders; their compiled forms are built into the
// program (compiled_shaders.h, made by cmake/EmbedFiles.cmake).

#include "frame_drawer.h"

#include "compiled_shaders.h"
#include "program_shader_cache.h"

#include "retricky/core/log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <tuple>

namespace game_window {

namespace {

// Textures not used for this many frames are removed from the GPU.
constexpr std::uint64_t kTextureUnusedFrames = 300;

// At most this many pipelines for the shaders written for the game's own are
// made in one frame, as making one can take the GPU driver several
// milliseconds. Draws that would need more use the general shaders for that
// frame.
constexpr int kNewOwnShaderPipelinesPerFrame = 2;

// How often the window's own timings are written to the log.
constexpr std::chrono::seconds kStatisticsInterval(10);

using Clock = std::chrono::steady_clock;

double millisecondsBetween(Clock::time_point start, Clock::time_point end) {
    return std::chrono::duration<double, std::milli>(end - start).count();
}

// What the window thread did since the last log line, to show where a slow
// frame's time goes on the window's side.
struct WindowStatistics {
    Clock::time_point intervalStart = Clock::now();
    std::uint64_t frames = 0;
    double waitingForScreen = 0; // Milliseconds; includes waiting for the GPU to catch up.
    double preparing = 0;        // Uploading textures and the frame's data.
    double recording = 0;        // Recording the draws.
    double submitting = 0;       // Handing them to the GPU.
    std::uint64_t batches = 0;
    std::uint64_t programDraws = 0;
    std::uint64_t ownShaderDraws = 0; // Batches drawn with shaders written for them.
    std::uint64_t corners = 0;        // Triangle corners drawn (three per triangle).
    std::uint64_t dataBytes = 0;      // Vertices, programs and constants uploaded.
    std::uint64_t textureUploads = 0;
    std::uint64_t textureBytes = 0;
    double slowestFrame = 0; // Milliseconds, from preparing to submitted.
    std::uint64_t newPipelines = 0;
    double makingPipelines = 0; // Milliseconds, included in recording.
};

// The vertex layout the shaders read (screen.vert.hlsl).
struct GpuVertex {
    float x, y, z, rhw;
    float diffuse[4];  // Red, green, blue, alpha from 0 to 1.
    float specular[4]; // The same.
    TextureCoordinates texture[kTextureStages];
};

// Uniforms for screen.vert.hlsl.
struct ScreenUniforms {
    float width = static_cast<float>(pictureWidth());
    float height = kGameHeight;
    float leftMargin = sideMargin();
    float sceneStretch = game_window::sceneStretch();
};

// Uniforms for program.vert.hlsl, one set per draw (see ProgramDraw).
struct ProgramUniforms {
    Uint32 programStart = 0; // Byte addresses in the frame data.
    Uint32 instructionCount = 0;
    Uint32 constantsStart = 0;
    Uint32 unused = 0;
    float screen[4] = {static_cast<float>(pictureWidth()), kGameHeight, sideMargin(),
                       game_window::sceneStretch()};
    float textureScaleU[4] = {};
    float textureScaleV[4] = {};
    Uint32 attributes[16][4] = {}; // Offset, stride, type, components.
    float attributeValues[16][4] = {};
};
static_assert(sizeof(ProgramUniforms) == 576, "Must match Draw in program.vert.hlsl");

// One shader in each form the GPU interfaces take.
struct ShaderCode {
    const std::uint8_t* spirv;
    std::size_t spirvSize;
    const std::uint8_t* dxil;
    std::size_t dxilSize;
    const std::uint8_t* msl;
    std::size_t mslSize;
};

template <std::size_t SpirvSize, std::size_t DxilSize, std::size_t MslSize>
ShaderCode shaderCode(const std::uint8_t (&spirv)[SpirvSize], const std::uint8_t (&dxil)[DxilSize],
                      const std::uint8_t (&msl)[MslSize]) {
    return {spirv, SpirvSize, dxil, DxilSize, msl, MslSize};
}

// ---- The chip's settings in SDL's terms ----
// RenderStates holds the numbers the Xbox graphics chip uses (OpenGL's).

SDL_GPUBlendFactor blendFactor(std::uint32_t chipFactor) {
    switch (chipFactor) {
    case 0x0000:
        return SDL_GPU_BLENDFACTOR_ZERO;
    case 0x0001:
        return SDL_GPU_BLENDFACTOR_ONE;
    case 0x0300:
        return SDL_GPU_BLENDFACTOR_SRC_COLOR;
    case 0x0301:
        return SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR;
    case 0x0302:
        return SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    case 0x0303:
        return SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    case 0x0304:
        return SDL_GPU_BLENDFACTOR_DST_ALPHA;
    case 0x0305:
        return SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA;
    case 0x0306:
        return SDL_GPU_BLENDFACTOR_DST_COLOR;
    case 0x0307:
        return SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_COLOR;
    case 0x0308:
        return SDL_GPU_BLENDFACTOR_SRC_ALPHA_SATURATE;
    // SDL has one constant colour factor; the constant alpha ones use it too.
    case 0x8001:
    case 0x8003:
        return SDL_GPU_BLENDFACTOR_CONSTANT_COLOR;
    case 0x8002:
    case 0x8004:
        return SDL_GPU_BLENDFACTOR_ONE_MINUS_CONSTANT_COLOR;
    default:
        return SDL_GPU_BLENDFACTOR_ONE;
    }
}

SDL_GPUBlendOp blendOperation(std::uint32_t chipEquation) {
    switch (chipEquation) {
    case 0x8007:
        return SDL_GPU_BLENDOP_MIN;
    case 0x8008:
        return SDL_GPU_BLENDOP_MAX;
    case 0x800A:
        return SDL_GPU_BLENDOP_SUBTRACT;
    case 0x800B:
        return SDL_GPU_BLENDOP_REVERSE_SUBTRACT;
    default:
        return SDL_GPU_BLENDOP_ADD;
    }
}

// The chip's comparisons are 0x200 (never) to 0x207 (always), in the same
// order as SDL's, which start at 1.
SDL_GPUCompareOp compareOperation(std::uint32_t chipFunction) {
    if (chipFunction < 0x200 || chipFunction > 0x207) {
        return SDL_GPU_COMPAREOP_ALWAYS;
    }
    return static_cast<SDL_GPUCompareOp>(chipFunction - 0x200 + SDL_GPU_COMPAREOP_NEVER);
}

SDL_GPUStencilOp stencilOperation(std::uint32_t chipOperation) {
    switch (chipOperation) {
    case 0x0000:
        return SDL_GPU_STENCILOP_ZERO;
    case 0x1E01:
        return SDL_GPU_STENCILOP_REPLACE;
    case 0x1E02:
        return SDL_GPU_STENCILOP_INCREMENT_AND_CLAMP;
    case 0x1E03:
        return SDL_GPU_STENCILOP_DECREMENT_AND_CLAMP;
    case 0x150A:
        return SDL_GPU_STENCILOP_INVERT;
    case 0x8507:
        return SDL_GPU_STENCILOP_INCREMENT_AND_WRAP;
    case 0x8508:
        return SDL_GPU_STENCILOP_DECREMENT_AND_WRAP;
    default:
        return SDL_GPU_STENCILOP_KEEP;
    }
}

SDL_GPUColorComponentFlags colourComponents(std::uint32_t chipMask) {
    SDL_GPUColorComponentFlags flags = 0;
    if (chipMask & 0x00010000) {
        flags |= SDL_GPU_COLORCOMPONENT_R;
    }
    if (chipMask & 0x00000100) {
        flags |= SDL_GPU_COLORCOMPONENT_G;
    }
    if (chipMask & 0x00000001) {
        flags |= SDL_GPU_COLORCOMPONENT_B;
    }
    if (chipMask & 0x01000000) {
        flags |= SDL_GPU_COLORCOMPONENT_A;
    }
    return flags;
}

// ---- Texture sampling in SDL's terms ----
// TextureSampling holds Direct3D's numbers.

SDL_GPUSamplerAddressMode addressMode(std::uint32_t address) {
    switch (address) {
    case TextureSampling::kMirror:
        return SDL_GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT;
    case TextureSampling::kClamp:
    case TextureSampling::kBorder: // SDL has no border colour.
    case TextureSampling::kClampToEdge:
        return SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    default:
        return SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    }
}

// Every filter but "point" blends the nearest texture pixels; anisotropic
// filtering is switched on separately.
SDL_GPUFilter textureFilter(std::uint32_t filter) {
    return filter == TextureSampling::kNoFilter || filter == TextureSampling::kPoint
               ? SDL_GPU_FILTER_NEAREST
               : SDL_GPU_FILTER_LINEAR;
}

// The most anisotropic filtering asked for when TextureFiltering::kSharper
// is chosen.
constexpr float kSharperAnisotropy = 16.0f;

// A level of detail past any texture's last mip level, so all are used.
constexpr float kAllMipLevels = 1000.0f;

// Everything that makes one sampler differ from another.
using SamplerKey = std::tuple<std::uint32_t, std::uint32_t, std::uint32_t, SDL_GPUFilter,
                              SDL_GPUFilter, std::uint32_t, float, float>;

// The sampler settings for a texture stage, as the game set it (and with
// sharper filtering, if chosen).
SamplerKey samplerKey(const TextureSampling& sampling) {
    float anisotropy = 1.0f;
    if (sampling.minifyFilter == TextureSampling::kAnisotropic) {
        anisotropy = static_cast<float>(sampling.maxAnisotropy);
    }
    if (textureFiltering() == TextureFiltering::kSharper &&
        sampling.mipFilter != TextureSampling::kNoFilter) {
        anisotropy = kSharperAnisotropy;
    }
    return {sampling.addressU,
            sampling.addressV,
            sampling.addressW,
            textureFilter(sampling.minifyFilter),
            textureFilter(sampling.magnifyFilter),
            sampling.mipFilter,
            sampling.mipLevelBias,
            anisotropy};
}

// A pipeline is made for each combination of the render states that are
// built into pipelines. The others (the alpha test, the stencil reference and
// the blend colour) are given while drawing, so they are left out of the key.
RenderStates pipelineKey(RenderStates states) {
    states.alphaTest = false;
    states.alphaFunction = 0;
    states.alphaReference = 0;
    states.stencilReference = 0;
    states.blendColour = 0;
    if (!states.blend) {
        states.blendSource = 0;
        states.blendDestination = 0;
        states.blendEquation = 0;
    }
    if (!states.depthTest) {
        states.depthWrite = false;
        states.depthFunction = 0;
    }
    if (!states.stencilTest) {
        states.stencilFunction = 0;
        states.stencilReadMask = 0;
        states.stencilWriteMask = 0;
        states.stencilFail = 0;
        states.stencilDepthFail = 0;
        states.stencilPass = 0;
    }
    return states;
}

struct PipelineKeyLess {
    bool operator()(const RenderStates& a, const RenderStates& b) const {
        auto fields = [](const RenderStates& s) {
            return std::make_tuple(s.blend, s.blendSource, s.blendDestination, s.blendEquation,
                                   s.colourMask, s.depthTest, s.depthWrite, s.depthFunction,
                                   s.stencilTest, s.stencilFunction, s.stencilReadMask,
                                   s.stencilWriteMask, s.stencilFail, s.stencilDepthFail,
                                   s.stencilPass, s.cullMode);
        };
        return fields(a) < fields(b);
    }
};

// A pipeline for shaders written for the game's own (see
// program_shader_cache.h): one per pair of shaders and render states.
struct OwnShaderPipelineKey {
    SDL_GPUShader* vertexShader;
    SDL_GPUShader* pixelShader;
    RenderStates states;
};

struct OwnShaderPipelineKeyLess {
    bool operator()(const OwnShaderPipelineKey& a, const OwnShaderPipelineKey& b) const {
        if (a.vertexShader != b.vertexShader) {
            return std::less<SDL_GPUShader*>()(a.vertexShader, b.vertexShader);
        }
        if (a.pixelShader != b.pixelShader) {
            return std::less<SDL_GPUShader*>()(a.pixelShader, b.pixelShader);
        }
        return PipelineKeyLess()(a.states, b.states);
    }
};

// Uniforms for screen.frag.hlsl: the game's pixel shader, rearranged into
// the order the shader reads it. Each stage's words are the game's own.
struct CombinerUniforms {
    std::uint32_t rgbInputs[8];
    std::uint32_t alphaInputs[8];
    std::uint32_t rgbOutputs[8];
    std::uint32_t alphaOutputs[8];
    float constant0[8][4];
    float constant1[8][4];
    std::uint32_t finalInputsAToD;
    std::uint32_t finalInputsEToG;
    std::uint32_t combinerCount; // Number of stages and flags.
    std::uint32_t textureModes;
    float finalConstant0[4];
    float finalConstant1[4];
    float fogColour[4];
    std::uint32_t noPixelShader;  // 1: texture 0 times the diffuse colour.
    std::uint32_t fogMode;        // Fog::Mode.
    std::uint32_t alphaFunction;  // 0: no alpha test; else 1 (never) to 8 (always).
    std::uint32_t alphaReference; // 0 to 255.
    float fogRange[4];            // Start, end, density, 1 / (end - start).
};
static_assert(sizeof(CombinerUniforms) == 480, "Must match Combiners in screen.frag.hlsl");

// Where each part is in a D3DPIXELSHADERDEF (PixelShader::definition).
constexpr int kAlphaInputs = 0;
constexpr int kFinalInputsAToD = 8;
constexpr int kFinalInputsEToG = 9;
constexpr int kConstant0 = 10;
constexpr int kConstant1 = 18;
constexpr int kAlphaOutputs = 26;
constexpr int kRgbInputs = 34;
constexpr int kFinalConstant0 = 43;
constexpr int kFinalConstant1 = 44;
constexpr int kRgbOutputs = 45;
constexpr int kCombinerCount = 53;
constexpr int kTextureModes = 54;

// Texture stage 0 sampled with its u and v: what draws without a pixel
// shader use.
constexpr std::uint32_t kTextureMode2D = 1;

void colourToFloats(std::uint32_t argb, float out[4]) {
    out[0] = static_cast<float>((argb >> 16) & 0xFF) / 255.0f;
    out[1] = static_cast<float>((argb >> 8) & 0xFF) / 255.0f;
    out[2] = static_cast<float>(argb & 0xFF) / 255.0f;
    out[3] = static_cast<float>(argb >> 24) / 255.0f;
}

// When fog ends where it starts, Direct3D makes it go from none to full
// over 1/8192 of a unit.
constexpr float kSharpFogScale = 8192.0f;

CombinerUniforms combinerUniforms(const PixelShader* pixelShader, const RenderStates& states,
                                  const Fog& fog) {
    CombinerUniforms uniforms{};
    colourToFloats(fog.colour, uniforms.fogColour);
    uniforms.fogMode = fog.mode;
    uniforms.fogRange[0] = fog.start;
    uniforms.fogRange[1] = fog.end;
    uniforms.fogRange[2] = fog.density;
    uniforms.fogRange[3] = fog.end != fog.start ? 1.0f / (fog.end - fog.start) : kSharpFogScale;
    if (states.alphaTest) {
        // 1 (never) to 8 (always), as SDL numbers them; 0 is no test.
        uniforms.alphaFunction = compareOperation(states.alphaFunction);
        uniforms.alphaReference = states.alphaReference & 0xFF;
    }
    if (pixelShader == nullptr) {
        uniforms.noPixelShader = 1;
        uniforms.textureModes = kTextureMode2D;
        return uniforms;
    }
    const auto& words = pixelShader->definition;
    for (std::size_t stage = 0; stage < 8; ++stage) {
        uniforms.rgbInputs[stage] = words[kRgbInputs + stage];
        uniforms.alphaInputs[stage] = words[kAlphaInputs + stage];
        uniforms.rgbOutputs[stage] = words[kRgbOutputs + stage];
        uniforms.alphaOutputs[stage] = words[kAlphaOutputs + stage];
        colourToFloats(words[kConstant0 + stage], uniforms.constant0[stage]);
        colourToFloats(words[kConstant1 + stage], uniforms.constant1[stage]);
    }
    uniforms.finalInputsAToD = words[kFinalInputsAToD];
    uniforms.finalInputsEToG = words[kFinalInputsEToG];
    uniforms.combinerCount = words[kCombinerCount];
    uniforms.textureModes = words[kTextureModes];
    colourToFloats(words[kFinalConstant0], uniforms.finalConstant0);
    colourToFloats(words[kFinalConstant1], uniforms.finalConstant1);
    return uniforms;
}

GpuVertex toGpuVertex(const Vertex& vertex) {
    GpuVertex gpu{};
    gpu.x = vertex.x;
    gpu.y = vertex.y;
    gpu.z = vertex.z;
    gpu.rhw = vertex.rhw;
    colourToFloats(vertex.colour, gpu.diffuse);
    colourToFloats(vertex.specular, gpu.specular);
    for (int stage = 0; stage < kTextureStages; ++stage) {
        gpu.texture[stage] = vertex.texture[stage];
    }
    return gpu;
}

// Two triangles covering the screen, for full-screen pictures.
std::vector<Vertex> fullScreenTriangles() {
    auto corner = [](float x, float y, float u, float v) {
        Vertex vertex;
        vertex.x = x;
        vertex.y = y;
        vertex.texture[0].u = u;
        vertex.texture[0].v = v;
        return vertex;
    };
    const Vertex topLeft = corner(0, 0, 0, 0);
    const Vertex topRight = corner(kGameWidth, 0, 1, 0);
    const Vertex bottomLeft = corner(0, kGameHeight, 0, 1);
    const Vertex bottomRight = corner(kGameWidth, kGameHeight, 1, 1);
    return {topLeft, topRight, bottomRight, topLeft, bottomRight, bottomLeft};
}

class GpuDrawer final : public FrameDrawer {
  public:
    GpuDrawer(SDL_GPUDevice* device, SDL_Window* window) : device_(device), window_(window) {}

    ~GpuDrawer() override {
        for (auto& entry : textures_) {
            SDL_ReleaseGPUTexture(device_, entry.second.texture);
        }
        SDL_ReleaseGPUTexture(device_, fullScreen_);
        SDL_ReleaseGPUTexture(device_, white_);
        SDL_ReleaseGPUTexture(device_, picture_);
        SDL_ReleaseGPUTexture(device_, depth_);
        for (FrameBuffer* buffer : {&vertexBuffer_, &frameDataBuffer_, &indexBuffer_}) {
            SDL_ReleaseGPUBuffer(device_, buffer->buffer);
            SDL_ReleaseGPUTransferBuffer(device_, buffer->upload);
        }
        SDL_ReleaseGPUSampler(device_, sampler_);
        SDL_ReleaseGPUSampler(device_, pictureSampler_);
        SDL_ReleaseGPUSampler(device_, shownLevelSampler_);
        for (auto& entry : samplers_) {
            SDL_ReleaseGPUSampler(device_, entry.second);
        }
        SDL_ReleaseGPUGraphicsPipeline(device_, windowPipeline_);
        SDL_ReleaseGPUShader(device_, windowVertexShader_);
        SDL_ReleaseGPUShader(device_, windowPixelShader_);
        for (auto* pipelines : {&pipelines_, &programPipelines_}) {
            for (auto& entry : *pipelines) {
                SDL_ReleaseGPUGraphicsPipeline(device_, entry.second);
            }
        }
        for (auto& entry : ownShaderPipelines_) {
            SDL_ReleaseGPUGraphicsPipeline(device_, entry.second);
        }
        for (PendingDownloads& pending : pendingDownloads_) {
            SDL_WaitForGPUFences(device_, true, &pending.fence, 1);
            SDL_ReleaseGPUFence(device_, pending.fence);
            releaseDownloads(pending.downloads);
        }
        releaseDownloads(recordedDownloads_);
        for (auto& entry : visibilityPipelines_) {
            SDL_ReleaseGPUGraphicsPipeline(device_, entry.second);
        }
        SDL_ReleaseGPUTexture(device_, visibility_);
        SDL_ReleaseGPUShader(device_, visibilityShader_);
        programShaders_.reset(); // Releases its shaders.
        SDL_ReleaseGPUShader(device_, vertexShader_);
        SDL_ReleaseGPUShader(device_, programVertexShader_);
        SDL_ReleaseGPUShader(device_, fragmentShader_);
        SDL_ReleaseWindowFromGPUDevice(device_, window_);
        SDL_DestroyGPUDevice(device_);
    }

    // Makes everything that lasts the whole game. Returns false if something
    // could not be made (the reason is logged).
    bool start() {
        // Mailbox shows the newest finished frame at each screen refresh, without
        // tearing. Unlike plain vsync, a frame that takes the GPU a little longer
        // than one refresh does not have to wait for the refresh after next, so
        // the frame rate does not drop straight to half the refresh rate.
        const bool mailbox =
            SDL_WindowSupportsGPUPresentMode(device_, window_, SDL_GPU_PRESENTMODE_MAILBOX);
        SDL_SetGPUSwapchainParameters(device_, window_, SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
                                      mailbox ? SDL_GPU_PRESENTMODE_MAILBOX
                                              : SDL_GPU_PRESENTMODE_VSYNC);
        if (!chooseDepthFormat() || !makeShaders() || !makeSamplers() ||
            pipelineFor(RenderStates{}, false) == nullptr) {
            return false;
        }
        white_ = makeTexture(1, 1, SDL_GPU_TEXTUREUSAGE_SAMPLER);
        if (white_ == nullptr) {
            return false;
        }
        // Setting RETRICKY_NO_PROGRAM_SHADERS keeps every draw on the general
        // shaders, to compare the two.
        if (programVertexShader_ != nullptr &&
            SDL_getenv("RETRICKY_NO_PROGRAM_SHADERS") == nullptr) {
            programShaders_ = std::make_unique<ProgramShaderCache>(device_, shaderCacheFolder());
            if (!programShaders_->start()) {
                programShaders_.reset();
            }
        }
        const std::uint32_t whitePixel = 0xFFFFFFFF;
        SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device_);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        uploadPixels(copy, white_, &whitePixel, 1, 1);
        SDL_EndGPUCopyPass(copy);
        SDL_SubmitGPUCommandBuffer(commands);

        // For example "SDL GPU (direct3d12, NVIDIA GeForce RTX 3070, mailbox)".
        description_ = std::string("SDL GPU (") + SDL_GetGPUDeviceDriver(device_);
        const char* gpuName = SDL_GetStringProperty(SDL_GetGPUDeviceProperties(device_),
                                                    SDL_PROP_GPU_DEVICE_NAME_STRING, nullptr);
        if (gpuName != nullptr) {
            description_ += std::string(", ") + gpuName;
        }
        description_ += mailbox ? ", mailbox)" : ", vsync)";
        return true;
    }

    void draw(const Frame& frame, std::uint64_t frameNumber, const char* screenshotFile) override {
        const Clock::time_point waitStart = Clock::now();
        SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device_);
        if (commands == nullptr) {
            logGpuError("Could not start a frame");
            return;
        }
        // Waits for the screen's refresh, so the game runs at its rate.
        SDL_GPUTexture* window = nullptr;
        Uint32 windowWidth = 0;
        Uint32 windowHeight = 0;
        if (!SDL_WaitAndAcquireGPUSwapchainTexture(commands, window_, &window, &windowWidth,
                                                   &windowHeight)) {
            logGpuError("Could not get the window's picture");
        }
        if (window != nullptr) {
            makePictureFor(windowWidth, windowHeight);
        }
        if (programShaders_) {
            programShaders_->collectFinished();
        }
        newOwnShaderPipelines_ = 0;
        countFinishedDownloads();

        const Clock::time_point prepareStart = Clock::now();
        prepare(commands, frame, frameNumber);
        const Clock::time_point recordStart = Clock::now();
        if (picture_ != nullptr) {
            drawBatches(commands, frame);
            if (pictureLevels_ > 1) {
                // Each level half the one before: the picture shrunk in
                // steps, so a picture drawn much larger than the window
                // does not shimmer when shown.
                SDL_GenerateMipmapsForGPUTexture(commands, picture_);
            }
        }
        if (window != nullptr && picture_ != nullptr) {
            copyPictureToWindow(commands, window, windowWidth, windowHeight, frame.gammaRamp.get());
        }
        const Clock::time_point recordEnd = Clock::now();

        if (screenshotFile != nullptr && picture_ != nullptr) {
            submitAndSaveScreenshot(commands, screenshotFile); // Waits for the GPU.
            countDownloads(recordedDownloads_);
        } else if (!recordedDownloads_.empty()) {
            SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
            if (fence != nullptr) {
                pendingDownloads_.push_back({fence, std::move(recordedDownloads_)});
            }
            releaseDownloads(recordedDownloads_); // Only if not moved.
        } else {
            SDL_SubmitGPUCommandBuffer(commands);
        }
        removeUnusedTextures(frameNumber);

        const Clock::time_point drawEnd = Clock::now();
        statistics_.waitingForScreen += millisecondsBetween(waitStart, prepareStart);
        statistics_.preparing += millisecondsBetween(prepareStart, recordStart);
        statistics_.recording += millisecondsBetween(recordStart, recordEnd);
        statistics_.submitting += millisecondsBetween(recordEnd, drawEnd);
        statistics_.slowestFrame =
            std::max(statistics_.slowestFrame, millisecondsBetween(prepareStart, drawEnd));
        ++statistics_.frames;
        logStatisticsIfDue();
    }

    const char* description() const override {
        return description_.c_str();
    }

    bool runsVertexPrograms() const override {
        return programVertexShader_ != nullptr;
    }

  private:
    struct UploadedTexture {
        std::shared_ptr<const TextureImage> image; // Keeps the key alive.
        SDL_GPUTexture* texture = nullptr;
        std::uint64_t lastUsedFrame = 0;
    };

    // Where each batch's vertices are in the frame's vertex buffer, and the
    // textures it samples.
    struct PreparedBatch {
        Uint32 firstVertex = 0;
        Uint32 vertexCount = 0;
        SDL_GPUTextureSamplerBinding textures[kTextureStages] = {};

        // For draws whose vertex program the GPU runs: where their triangles
        // are in the frame's index buffer, and their uniforms.
        Uint32 firstIndex = 0;
        Uint32 indexCount = 0;
        ProgramUniforms program;
    };

    // A GPU buffer filled anew every frame, with the transfer buffer that
    // fills it.
    struct FrameBuffer {
        SDL_GPUBuffer* buffer = nullptr;
        SDL_GPUTransferBuffer* upload = nullptr;
        Uint32 capacity = 0;
    };

    void logGpuError(const char* what) {
        static int reported = 0;
        if (reported++ < 10) {
            retricky::core::logError("window", std::string(what) + ": " + SDL_GetError());
        }
    }

    // A depth buffer with a stencil buffer if the GPU has one (the game
    // uses the stencil for shadows), else without.
    bool chooseDepthFormat() {
        for (SDL_GPUTextureFormat format :
             {SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT, SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT,
              SDL_GPU_TEXTUREFORMAT_D24_UNORM, SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
              SDL_GPU_TEXTUREFORMAT_D16_UNORM}) {
            if (SDL_GPUTextureSupportsFormat(device_, format, SDL_GPU_TEXTURETYPE_2D,
                                             SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET)) {
                depthFormat_ = format;
                hasStencil_ = format == SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT ||
                              format == SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT;
                if (!hasStencil_) {
                    retricky::core::logInfo("window", "The GPU has no stencil buffer: no shadows");
                }
                return true;
            }
        }
        retricky::core::logError("window", "The GPU has no depth buffer format SDL can use");
        return false;
    }

    SDL_GPUShader* makeShader(SDL_GPUShaderStage stage, const ShaderCode& code, Uint32 samplers,
                              Uint32 storageBuffers) {
        const SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(device_);
        SDL_GPUShaderCreateInfo info{};
        info.stage = stage;
        info.entrypoint = "main";
        if (formats & SDL_GPU_SHADERFORMAT_SPIRV) {
            info.format = SDL_GPU_SHADERFORMAT_SPIRV;
            info.code = code.spirv;
            info.code_size = code.spirvSize;
        } else if (formats & SDL_GPU_SHADERFORMAT_DXIL) {
            info.format = SDL_GPU_SHADERFORMAT_DXIL;
            info.code = code.dxil;
            info.code_size = code.dxilSize;
        } else if (formats & SDL_GPU_SHADERFORMAT_MSL) {
            info.format = SDL_GPU_SHADERFORMAT_MSL;
            info.code = code.msl;
            info.code_size = code.mslSize;
            info.entrypoint = "main0"; // SPIRV-Cross names Metal entry points so.
        } else {
            retricky::core::logError("window", "The GPU takes no shader format ReTricky has");
            return nullptr;
        }
        info.num_uniform_buffers = 1;
        info.num_samplers = samplers;
        info.num_storage_buffers = storageBuffers;
        SDL_GPUShader* shader = SDL_CreateGPUShader(device_, &info);
        if (shader == nullptr) {
            logGpuError("Could not make a shader");
        }
        return shader;
    }

    bool makeShaders() {
        vertexShader_ =
            makeShader(SDL_GPU_SHADERSTAGE_VERTEX,
                       shaderCode(screen_vert_spv, screen_vert_dxil, screen_vert_msl), 0, 0);
        fragmentShader_ = makeShader(SDL_GPU_SHADERSTAGE_FRAGMENT,
                                     shaderCode(screen_frag_spv, screen_frag_dxil, screen_frag_msl),
                                     kTextureStages, 0);
        // Without this one, the game's vertex programs run on the processor.
        programVertexShader_ =
            makeShader(SDL_GPU_SHADERSTAGE_VERTEX,
                       shaderCode(program_vert_spv, program_vert_dxil, program_vert_msl), 0, 1);
        // Without this one, visibility tests are worked out on the processor.
        visibilityShader_ = makeShader(
            SDL_GPU_SHADERSTAGE_FRAGMENT,
            shaderCode(visibility_frag_spv, visibility_frag_dxil, visibility_frag_msl), 0, 0);
        // Without these, the game's gamma ramp is not applied.
        windowVertexShader_ =
            makeShader(SDL_GPU_SHADERSTAGE_VERTEX,
                       shaderCode(window_vert_spv, window_vert_dxil, window_vert_msl), 0, 0);
        windowPixelShader_ =
            makeShader(SDL_GPU_SHADERSTAGE_FRAGMENT,
                       shaderCode(window_frag_spv, window_frag_dxil, window_frag_msl), 1, 0);
        return vertexShader_ != nullptr && fragmentShader_ != nullptr;
    }

    // The pipeline for a draw's render states, made the first time they are
    // used. Null if it cannot be made.
    // runsProgram: for draws whose vertex program the GPU runs
    // (program.vert.hlsl), else for ready-made vertices (screen.vert.hlsl).
    SDL_GPUGraphicsPipeline* pipelineFor(const RenderStates& states, bool runsProgram) {
        auto& pipelines = runsProgram ? programPipelines_ : pipelines_;
        const RenderStates key = pipelineKey(states);
        auto found = pipelines.find(key);
        if (found != pipelines.end()) {
            return found->second;
        }
        SDL_GPUGraphicsPipeline* pipeline = timedMakePipeline(key, runsProgram);
        pipelines.emplace(key, pipeline);
        return pipeline;
    }

    // The pipeline for shaders written for the game's own, with these render
    // states. Null if it cannot be made, or not this frame.
    SDL_GPUGraphicsPipeline* ownShaderPipelineFor(const RenderStates& states, bool runsProgram,
                                                  SDL_GPUShader* vertexShader,
                                                  SDL_GPUShader* pixelShader) {
        const OwnShaderPipelineKey key{vertexShader, pixelShader, pipelineKey(states)};
        auto found = ownShaderPipelines_.find(key);
        if (found != ownShaderPipelines_.end()) {
            return found->second;
        }
        if (newOwnShaderPipelines_ >= kNewOwnShaderPipelinesPerFrame) {
            return nullptr;
        }
        ++newOwnShaderPipelines_;
        // Kept even if null, so that it is not tried again.
        SDL_GPUGraphicsPipeline* pipeline =
            timedMakePipeline(key.states, runsProgram, vertexShader, pixelShader);
        ownShaderPipelines_.emplace(key, pipeline);
        return pipeline;
    }

    // makePipeline, adding the time it takes to the statistics: the GPU
    // driver can take several milliseconds over a new pipeline, which shows
    // as a stutter.
    SDL_GPUGraphicsPipeline* timedMakePipeline(const RenderStates& states, bool runsProgram,
                                               SDL_GPUShader* ownVertexShader = nullptr,
                                               SDL_GPUShader* ownPixelShader = nullptr) {
        const Clock::time_point start = Clock::now();
        SDL_GPUGraphicsPipeline* pipeline =
            makePipeline(states, runsProgram, ownVertexShader, ownPixelShader);
        statistics_.makingPipelines += millisecondsBetween(start, Clock::now());
        ++statistics_.newPipelines;
        return pipeline;
    }

    // ownVertexShader and ownPixelShader: shaders written for the game's own
    // (see program_shader_cache.h), used instead of the built-in ones. Both or
    // neither. forVisibilityTest: for counting a visibility test's pixels
    // (see countVisiblePixels): only marks them, and changes no depth or
    // stencil.
    SDL_GPUGraphicsPipeline* makePipeline(const RenderStates& states, bool runsProgram,
                                          SDL_GPUShader* ownVertexShader = nullptr,
                                          SDL_GPUShader* ownPixelShader = nullptr,
                                          bool forVisibilityTest = false) {
        SDL_GPUVertexBufferDescription buffer{};
        buffer.slot = 0;
        buffer.pitch = sizeof(GpuVertex);
        buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

        constexpr Uint32 kAttributeCount = 3 + kTextureStages;
        SDL_GPUVertexAttribute attributes[kAttributeCount]{};
        attributes[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(GpuVertex, x)};
        attributes[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(GpuVertex, diffuse)};
        attributes[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(GpuVertex, specular)};
        for (Uint32 stage = 0; stage < kTextureStages; ++stage) {
            attributes[3 + stage] = {3 + stage, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4,
                                     static_cast<Uint32>(offsetof(GpuVertex, texture) +
                                                         stage * sizeof(TextureCoordinates))};
        }

        SDL_GPUColorTargetDescription target{};
        target.format = kPictureFormat;
        target.blend_state.enable_blend = states.blend;
        target.blend_state.src_color_blendfactor = blendFactor(states.blendSource);
        target.blend_state.dst_color_blendfactor = blendFactor(states.blendDestination);
        target.blend_state.color_blend_op = blendOperation(states.blendEquation);
        target.blend_state.src_alpha_blendfactor = blendFactor(states.blendSource);
        target.blend_state.dst_alpha_blendfactor = blendFactor(states.blendDestination);
        target.blend_state.alpha_blend_op = blendOperation(states.blendEquation);
        target.blend_state.enable_color_write_mask = true;
        target.blend_state.color_write_mask = colourComponents(states.colourMask);

        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.fragment_shader = ownPixelShader != nullptr ? ownPixelShader : fragmentShader_;
        if (runsProgram) {
            // The shader reads the vertices from the frame data itself.
            info.vertex_shader =
                ownVertexShader != nullptr ? ownVertexShader : programVertexShader_;
        } else {
            info.vertex_shader = ownVertexShader != nullptr ? ownVertexShader : vertexShader_;
            info.vertex_input_state.vertex_buffer_descriptions = &buffer;
            info.vertex_input_state.num_vertex_buffers = 1;
            info.vertex_input_state.vertex_attributes = attributes;
            info.vertex_input_state.num_vertex_attributes = kAttributeCount;
        }
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        // Triangles whose corners go round the culled way are back faces.
        info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        if (states.cullMode == RenderStates::kCullClockwise) {
            info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
            info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        } else if (states.cullMode == RenderStates::kCullCounterClockwise) {
            info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
            info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_CLOCKWISE;
        }

        SDL_GPUDepthStencilState& depth = info.depth_stencil_state;
        depth.enable_depth_test = states.depthTest;
        depth.enable_depth_write = states.depthTest && states.depthWrite;
        depth.compare_op = compareOperation(states.depthFunction);
        depth.enable_stencil_test = states.stencilTest && hasStencil_;
        if (depth.enable_stencil_test) {
            SDL_GPUStencilOpState stencil{};
            stencil.fail_op = stencilOperation(states.stencilFail);
            stencil.depth_fail_op = stencilOperation(states.stencilDepthFail);
            stencil.pass_op = stencilOperation(states.stencilPass);
            stencil.compare_op = compareOperation(states.stencilFunction);
            depth.front_stencil_state = stencil;
            depth.back_stencil_state = stencil;
            depth.compare_mask = static_cast<Uint8>(states.stencilReadMask);
            depth.write_mask = static_cast<Uint8>(states.stencilWriteMask);
        }

        if (forVisibilityTest) {
            info.fragment_shader = visibilityShader_;
            target.blend_state = SDL_GPUColorTargetBlendState{};
            depth.enable_depth_write = false;
            depth.enable_stencil_test = false;
        }

        info.target_info.color_target_descriptions = &target;
        info.target_info.num_color_targets = 1;
        info.target_info.depth_stencil_format = depthFormat_;
        info.target_info.has_depth_stencil_target = true;

        SDL_GPUGraphicsPipeline* pipeline = SDL_CreateGPUGraphicsPipeline(device_, &info);
        if (pipeline == nullptr) {
            logGpuError("Could not make a drawing pipeline");
        }
        return pipeline;
    }

    bool makeSamplers() {
        SDL_GPUSamplerCreateInfo info{};
        info.min_filter = SDL_GPU_FILTER_LINEAR;
        info.mag_filter = SDL_GPU_FILTER_LINEAR;
        info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        sampler_ = SDL_CreateGPUSampler(device_, &info);

        info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        pictureSampler_ = SDL_CreateGPUSampler(device_, &info);
        if (sampler_ == nullptr || pictureSampler_ == nullptr) {
            logGpuError("Could not make a texture sampler");
            return false;
        }
        return true;
    }

    // The sampler that reads a game texture the way the game asked, made the
    // first time it is needed. Falls back to the plain one if it cannot be
    // made (anisotropic filtering, for example, is not on every GPU).
    SDL_GPUSampler* samplerFor(const TextureSampling& sampling) {
        const SamplerKey key = samplerKey(sampling);
        auto found = samplers_.find(key);
        if (found != samplers_.end()) {
            return found->second != nullptr ? found->second : sampler_;
        }
        const auto& [addressU, addressV, addressW, minify, magnify, mipFilter, bias, anisotropy] =
            key;
        SDL_GPUSamplerCreateInfo info{};
        info.min_filter = minify;
        info.mag_filter = magnify;
        info.mipmap_mode = mipFilter == TextureSampling::kPoint ? SDL_GPU_SAMPLERMIPMAPMODE_NEAREST
                                                                : SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
        info.address_mode_u = addressMode(addressU);
        info.address_mode_v = addressMode(addressV);
        info.address_mode_w = addressMode(addressW);
        info.mip_lod_bias = bias;
        info.min_lod = 0.0f;
        // Without a mip filter only the full-size picture is read.
        info.max_lod = mipFilter == TextureSampling::kNoFilter ? 0.0f : kAllMipLevels;
        info.enable_anisotropy = anisotropy > 1.0f;
        info.max_anisotropy = anisotropy;
        SDL_GPUSampler* sampler = SDL_CreateGPUSampler(device_, &info);
        if (sampler == nullptr && info.enable_anisotropy) {
            info.enable_anisotropy = false;
            info.max_anisotropy = 1.0f;
            sampler = SDL_CreateGPUSampler(device_, &info);
        }
        // Kept even if null, so that it is not tried again.
        samplers_.emplace(key, sampler);
        if (sampler == nullptr) {
            logGpuError("Could not make a texture sampler");
            return sampler_;
        }
        return sampler;
    }

    SDL_GPUTexture* makeTexture(Uint32 width, Uint32 height, SDL_GPUTextureUsageFlags usage,
                                SDL_GPUTextureFormat format = kPictureFormat, Uint32 levels = 1) {
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = format;
        info.usage = usage;
        info.width = width;
        info.height = height;
        info.layer_count_or_depth = 1;
        info.num_levels = levels;
        SDL_GPUTexture* texture = SDL_CreateGPUTexture(device_, &info);
        if (texture == nullptr) {
            logGpuError("Could not make a texture");
        }
        return texture;
    }

    // Copies RGBA pixels into a texture (or one of its mip levels), as part
    // of a copy pass.
    void uploadPixels(SDL_GPUCopyPass* copy, SDL_GPUTexture* texture, const void* pixels,
                      Uint32 width, Uint32 height, Uint32 level = 0) {
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        info.size = width * height * 4;
        SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device_, &info);
        if (transfer == nullptr) {
            logGpuError("Could not make room to upload a texture");
            return;
        }
        void* mapped = SDL_MapGPUTransferBuffer(device_, transfer, false);
        if (mapped != nullptr) {
            std::memcpy(mapped, pixels, info.size);
            SDL_UnmapGPUTransferBuffer(device_, transfer);

            SDL_GPUTextureTransferInfo source{};
            source.transfer_buffer = transfer;
            SDL_GPUTextureRegion destination{};
            destination.texture = texture;
            destination.mip_level = level;
            destination.w = width;
            destination.h = height;
            destination.d = 1;
            SDL_UploadToGPUTexture(copy, &source, &destination, false);
        }
        // Released once the GPU has finished with it.
        SDL_ReleaseGPUTransferBuffer(device_, transfer);
    }

    SDL_GPUTexture* textureFor(SDL_GPUCopyPass* copy,
                               const std::shared_ptr<const TextureImage>& image,
                               std::uint64_t frameNumber) {
        if (!image || image->width == 0 || image->height == 0) {
            return white_;
        }
        auto found = textures_.find(image.get());
        if (found == textures_.end()) {
            SDL_GPUTexture* texture =
                makeTexture(image->width, image->height, SDL_GPU_TEXTUREUSAGE_SAMPLER,
                            kPictureFormat, std::max<Uint32>(1, image->levels));
            if (texture == nullptr) {
                return white_;
            }
            image->waitUntilDecoded();
            uploadPixels(copy, texture, image->pixels.data(), image->width, image->height);
            ++statistics_.textureUploads;
            statistics_.textureBytes += std::uint64_t{image->width} * image->height * 4;
            // Its mip levels, each half the size of the one before.
            for (std::size_t i = 0; i < image->smallerLevels.size(); ++i) {
                const auto level = static_cast<Uint32>(i + 1);
                const Uint32 width = std::max<Uint32>(1, image->width >> level);
                const Uint32 height = std::max<Uint32>(1, image->height >> level);
                if (level >= image->levels ||
                    image->smallerLevels[i].size() != std::size_t{width} * height) {
                    break;
                }
                uploadPixels(copy, texture, image->smallerLevels[i].data(), width, height, level);
                statistics_.textureBytes += std::uint64_t{width} * height * 4;
            }
            found = textures_.emplace(image.get(), UploadedTexture{image, texture, 0}).first;
        }
        found->second.lastUsedFrame = frameNumber;
        return found->second.texture;
    }

    // Full-screen pictures (video frames) change every frame, so they share
    // one texture instead of filling the texture cache.
    SDL_GPUTexture* fullScreenTextureFor(SDL_GPUCopyPass* copy,
                                         const std::shared_ptr<const TextureImage>& picture) {
        if (!picture || picture->width == 0 || picture->height == 0) {
            return white_;
        }
        if (fullScreen_ == nullptr || fullScreenWidth_ != picture->width ||
            fullScreenHeight_ != picture->height) {
            SDL_ReleaseGPUTexture(device_, fullScreen_);
            fullScreen_ =
                makeTexture(picture->width, picture->height, SDL_GPU_TEXTUREUSAGE_SAMPLER);
            fullScreenWidth_ = picture->width;
            fullScreenHeight_ = picture->height;
            fullScreenImage_ = nullptr;
            if (fullScreen_ == nullptr) {
                return white_;
            }
        }
        if (fullScreenImage_ != picture) {
            picture->waitUntilDecoded();
            uploadPixels(copy, fullScreen_, picture->pixels.data(), picture->width,
                         picture->height);
            ++statistics_.textureUploads;
            statistics_.textureBytes += std::uint64_t{picture->width} * picture->height * 4;
            fullScreenImage_ = picture;
        }
        return fullScreen_;
    }

    // The game picture is drawn at the largest multiple of its size in game
    // pixels (640 x 480 at 4:3) that is not taller than it is shown in the
    // window, times the render scale, so it stays sharp. A picture at least
    // twice as tall as it is shown gets smaller copies of itself (mip
    // levels) down to the size it is shown at.
    void makePictureFor(Uint32 windowWidth, Uint32 windowHeight) {
        const Uint32 shownHeight = shownPictureSize(windowWidth, windowHeight).second;
        const Uint32 wantedHeight = shownHeight * static_cast<Uint32>(renderScale()) / 100;
        Uint32 scale = std::max<Uint32>(1, wantedHeight / kGameHeight);
        bool limited = false;
        while (scale > 1 && static_cast<Uint32>(pictureWidth()) * scale > kLargestPicture) {
            --scale;
            limited = true;
        }
        Uint32 levels = 1;
        while ((kGameHeight * scale >> levels) >= shownHeight && levels < kMostPictureLevels) {
            ++levels;
        }
        if (picture_ != nullptr && scale == pictureScale_ && levels == pictureLevels_) {
            return;
        }
        SDL_ReleaseGPUTexture(device_, picture_);
        SDL_ReleaseGPUTexture(device_, depth_);
        SDL_ReleaseGPUTexture(device_, visibility_);
        visibility_ = nullptr; // Made again at the new size when needed.
        SDL_ReleaseGPUSampler(device_, shownLevelSampler_);
        shownLevelSampler_ = nullptr;
        pictureScale_ = scale;
        pictureLevels_ = levels;
        const Uint32 width = static_cast<Uint32>(pictureWidth()) * scale;
        const Uint32 height = kGameHeight * scale;
        picture_ = makeTexture(width, height,
                               SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER,
                               kPictureFormat, levels);
        if (levels > 1) {
            // Reads only the level the size it is shown at.
            SDL_GPUSamplerCreateInfo info{};
            info.min_filter = SDL_GPU_FILTER_LINEAR;
            info.mag_filter = SDL_GPU_FILTER_LINEAR;
            info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
            info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
            info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
            info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
            info.min_lod = static_cast<float>(levels - 1);
            info.max_lod = static_cast<float>(levels - 1);
            shownLevelSampler_ = SDL_CreateGPUSampler(device_, &info);
        }
        depth_ =
            makeTexture(width, height, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, depthFormat_);
        if (picture_ == nullptr || depth_ == nullptr) {
            SDL_ReleaseGPUTexture(device_, picture_);
            SDL_ReleaseGPUTexture(device_, depth_);
            picture_ = nullptr;
            depth_ = nullptr;
            return;
        }
        // The render scale drawn can differ from the one asked for: the
        // picture is a whole multiple of the game's own size.
        const Uint32 drawnPercent = height * 100 / shownHeight;
        retricky::core::logInfo(
            "window", "Drawing the game at " + std::to_string(width) + " x " +
                          std::to_string(height) + ", shown " + std::to_string(shownHeight) +
                          " high in the window: render scale " + std::to_string(drawnPercent) +
                          "% (asked for " + std::to_string(renderScale()) + "%" +
                          (limited ? "; held back by the largest picture the GPU can make)" : ")"));
    }

    // Uploads the frame's new textures and all its vertices.
    void prepare(SDL_GPUCommandBuffer* commands, const Frame& frame, std::uint64_t frameNumber) {
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        vertices_.clear();
        prepared_.clear();
        frameData_.clear();
        indices_.clear();
        frameInstructions_.clear();
        frameConstants_.clear();
        for (const Batch& batch : frame.batches) {
            PreparedBatch prepared;
            prepared.firstVertex = static_cast<Uint32>(vertices_.size());
            for (SDL_GPUTextureSamplerBinding& texture : prepared.textures) {
                texture = {white_, sampler_};
            }
            if (batch.kind == Batch::Kind::kFullScreen) {
                prepared.textures[0] = {fullScreenTextureFor(copy, batch.settings.textures[0]),
                                        pictureSampler_};
                for (const Vertex& vertex : fullScreenTriangles()) {
                    vertices_.push_back(toGpuVertex(vertex));
                }
            } else if (batch.kind == Batch::Kind::kTriangles) {
                prepareTextures(copy, batch.settings, frameNumber, prepared);
                for (const Vertex& vertex : batch.triangles) {
                    vertices_.push_back(toGpuVertex(vertex));
                }
            } else if (batch.kind == Batch::Kind::kProgram && batch.program) {
                prepareTextures(copy, batch.settings, frameNumber, prepared);
                prepareProgramDraw(*batch.program, prepared);
                ++statistics_.programDraws;
            }
            prepared.vertexCount = static_cast<Uint32>(vertices_.size()) - prepared.firstVertex;
            prepared_.push_back(prepared);
        }
        const auto byteCount = [](const auto& items) {
            return static_cast<Uint32>(items.size() * sizeof(items[0]));
        };
        statistics_.batches += frame.batches.size();
        statistics_.corners += vertices_.size() + indices_.size();
        statistics_.dataBytes += byteCount(vertices_) + byteCount(frameData_) + byteCount(indices_);
        if (!upload(copy, vertexBuffer_, SDL_GPU_BUFFERUSAGE_VERTEX, vertices_.data(),
                    byteCount(vertices_))) {
            vertices_.clear();
        }
        if (!upload(copy, frameDataBuffer_, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ,
                    frameData_.data(), byteCount(frameData_)) ||
            !upload(copy, indexBuffer_, SDL_GPU_BUFFERUSAGE_INDEX, indices_.data(),
                    byteCount(indices_))) {
            indices_.clear();
        }
        SDL_EndGPUCopyPass(copy);
    }

    // Uploads a draw's textures if they are new, and picks the samplers that
    // read them the way the game asked.
    void prepareTextures(SDL_GPUCopyPass* copy, const DrawSettings& settings,
                         std::uint64_t frameNumber, PreparedBatch& prepared) {
        for (int stage = 0; stage < kTextureStages; ++stage) {
            if (settings.textures[stage]) {
                prepared.textures[stage] = {textureFor(copy, settings.textures[stage], frameNumber),
                                            samplerFor(settings.sampling[stage])};
            }
        }
    }

    // Adds bytes to the frame data, at a multiple of 4 bytes (the shader
    // reads whole words), and returns where they start.
    Uint32 addFrameData(const void* data, std::size_t bytes) {
        frameData_.resize((frameData_.size() + 3) / 4 * 4);
        const auto start = static_cast<Uint32>(frameData_.size());
        const auto* first = static_cast<const std::byte*>(data);
        frameData_.insert(frameData_.end(), first, first + bytes);
        return start;
    }

    // Puts a draw's instructions, constants and vertex data into the frame
    // data (instructions and constants once per frame, however many draws
    // share them), its triangles into the frame's indices, and fills in its
    // uniforms.
    void prepareProgramDraw(const ProgramDraw& draw, PreparedBatch& prepared) {
        if (!draw.instructions || !draw.constants || draw.instructions->empty()) {
            return;
        }
        ProgramUniforms& uniforms = prepared.program;
        auto instructions = frameInstructions_.find(draw.instructions.get());
        if (instructions == frameInstructions_.end()) {
            const std::vector<std::uint32_t>& words = *draw.instructions;
            const Uint32 start = addFrameData(words.data(), words.size() * sizeof(words[0]));
            instructions = frameInstructions_.emplace(draw.instructions.get(), start).first;
        }
        uniforms.programStart = instructions->second;
        uniforms.instructionCount = static_cast<Uint32>(draw.instructions->size() / 4);

        auto constants = frameConstants_.find(draw.constants.get());
        if (constants == frameConstants_.end()) {
            const Uint32 start = addFrameData(draw.constants->data(), sizeof(*draw.constants));
            constants = frameConstants_.emplace(draw.constants.get(), start).first;
        }
        uniforms.constantsStart = constants->second;

        const Uint32 vertexDataStart = addFrameData(draw.vertexData.data(), draw.vertexData.size());
        for (std::size_t i = 0; i < draw.attributes.size(); ++i) {
            const ProgramDraw::Attribute& attribute = draw.attributes[i];
            uniforms.attributes[i][0] = vertexDataStart + attribute.offset;
            uniforms.attributes[i][1] = attribute.stride;
            uniforms.attributes[i][2] = attribute.type;
            uniforms.attributes[i][3] = attribute.components;
            std::copy(attribute.value.begin(), attribute.value.end(), uniforms.attributeValues[i]);
        }
        for (int stage = 0; stage < kTextureStages; ++stage) {
            uniforms.textureScaleU[stage] = draw.textureScaleU[static_cast<std::size_t>(stage)];
            uniforms.textureScaleV[stage] = draw.textureScaleV[static_cast<std::size_t>(stage)];
        }

        prepared.firstIndex = static_cast<Uint32>(indices_.size());
        prepared.indexCount = static_cast<Uint32>(draw.indices.size());
        indices_.insert(indices_.end(), draw.indices.begin(), draw.indices.end());
    }

    // Copies a frame's worth of data into a GPU buffer, making the buffer
    // bigger first if needed. Returns false if it could not.
    bool upload(SDL_GPUCopyPass* copy, FrameBuffer& target, SDL_GPUBufferUsageFlags usage,
                const void* data, Uint32 bytes) {
        if (bytes == 0) {
            return true;
        }
        if (bytes > target.capacity) {
            // Grow to the next power of two, so this rarely happens.
            Uint32 capacity = 64 * 1024;
            while (capacity < bytes) {
                capacity *= 2;
            }
            SDL_ReleaseGPUBuffer(device_, target.buffer);
            SDL_ReleaseGPUTransferBuffer(device_, target.upload);
            SDL_GPUBufferCreateInfo bufferInfo{};
            bufferInfo.usage = usage;
            bufferInfo.size = capacity;
            target.buffer = SDL_CreateGPUBuffer(device_, &bufferInfo);
            SDL_GPUTransferBufferCreateInfo transferInfo{};
            transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            transferInfo.size = capacity;
            target.upload = SDL_CreateGPUTransferBuffer(device_, &transferInfo);
            target.capacity = (target.buffer && target.upload) ? capacity : 0;
            if (target.capacity == 0) {
                logGpuError("Could not make room for the frame's drawing data");
                return false;
            }
        }
        // Cycling lets the GPU finish the last frame while this one is filled.
        void* mapped = SDL_MapGPUTransferBuffer(device_, target.upload, true);
        if (mapped == nullptr) {
            return false;
        }
        std::memcpy(mapped, data, bytes);
        SDL_UnmapGPUTransferBuffer(device_, target.upload);

        SDL_GPUTransferBufferLocation source{target.upload, 0};
        SDL_GPUBufferRegion destination{target.buffer, 0, bytes};
        SDL_UploadToGPUBuffer(copy, &source, &destination, true);
        return true;
    }

    // Starts drawing into the picture. clearColour: null keeps the picture.
    // clearDepth: false keeps the depth and stencil buffers too.
    SDL_GPURenderPass* beginPicturePass(SDL_GPUCommandBuffer* commands,
                                        const SDL_FColor* clearColour, bool clearDepth = true) {
        SDL_GPUColorTargetInfo colour{};
        colour.texture = picture_;
        colour.load_op = clearColour ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
        if (clearColour) {
            colour.clear_color = *clearColour;
        }
        colour.store_op = SDL_GPU_STOREOP_STORE;

        SDL_GPUDepthStencilTargetInfo depth{};
        depth.texture = depth_;
        depth.clear_depth = 1.0f;
        const SDL_GPULoadOp depthLoad = clearDepth ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
        depth.load_op = depthLoad;
        depth.store_op = SDL_GPU_STOREOP_STORE;
        depth.clear_stencil = 0;
        depth.stencil_load_op = hasStencil_ ? depthLoad : SDL_GPU_LOADOP_DONT_CARE;
        depth.stencil_store_op = hasStencil_ ? SDL_GPU_STOREOP_STORE : SDL_GPU_STOREOP_DONT_CARE;

        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &colour, 1, &depth);
        bindFrameBuffers(pass);
        return pass;
    }

    // Binds the frame's frame data and index buffers to a pass. The vertex
    // buffer is bound before each draw that reads it (see drawReadyMadeVertices).
    void bindFrameBuffers(SDL_GPURenderPass* pass) {
        if (pass != nullptr && !indices_.empty()) {
            SDL_BindGPUVertexStorageBuffers(pass, 0, &frameDataBuffer_.buffer, 1);
            SDL_GPUBufferBinding binding{indexBuffer_.buffer, 0};
            SDL_BindGPUIndexBuffer(pass, &binding, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        }
    }

    void drawBatches(SDL_GPUCommandBuffer* commands, const Frame& frame) {
        const ScreenUniforms screenUniforms;
        bool screenUniformsSet = false; // Program draws set uniforms of their own.

        const std::uint32_t argb = frame.clearColour;
        const SDL_FColor clearColour{static_cast<float>((argb >> 16) & 0xFF) / 255.0f,
                                     static_cast<float>((argb >> 8) & 0xFF) / 255.0f,
                                     static_cast<float>(argb & 0xFF) / 255.0f, 1.0f};
        SDL_GPURenderPass* pass = beginPicturePass(commands, &clearColour);
        if (pass == nullptr) {
            logGpuError("Could not start drawing");
            return;
        }
        for (std::size_t i = 0; i < frame.batches.size(); ++i) {
            const Batch& batch = frame.batches[i];
            const PreparedBatch& prepared = prepared_[i];
            if (batch.kind == Batch::Kind::kClearDepth) {
                // A new pass that keeps the picture and clears the depth.
                SDL_EndGPURenderPass(pass);
                pass = beginPicturePass(commands, nullptr);
                if (pass == nullptr) {
                    return;
                }
                continue;
            }
            const bool runsProgram = batch.kind == Batch::Kind::kProgram;
            if (runsProgram ? (prepared.indexCount == 0 || indices_.empty())
                            : (prepared.vertexCount == 0 || vertices_.empty())) {
                continue;
            }
            if (runsProgram && batch.settings.visibilityTest.active) {
                pass = countVisiblePixels(commands, pass, batch, prepared);
                if (pass == nullptr) {
                    return;
                }
                screenUniformsSet = false; // The count's draw set the program's.
            }
            const RenderStates& states = batch.settings.states;
            SDL_GPUGraphicsPipeline* pipeline = nullptr;
            if (programShaders_) {
                // Both are asked for, so both get queued if they are new.
                SDL_GPUShader* vertexShader =
                    runsProgram ? programShaders_->vertexShaderFor(batch.program->instructions,
                                                                   batch.program->attributes)
                                : programShaders_->screenVertexShader();
                SDL_GPUShader* pixelShader =
                    programShaders_->pixelShaderFor(batch.settings.pixelShader);
                if (vertexShader != nullptr && pixelShader != nullptr) {
                    pipeline = ownShaderPipelineFor(states, runsProgram, vertexShader, pixelShader);
                }
                if (pipeline != nullptr) {
                    ++statistics_.ownShaderDraws;
                }
            }
            if (pipeline == nullptr) {
                pipeline = pipelineFor(states, runsProgram);
            }
            if (pipeline == nullptr) {
                continue;
            }
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            if (states.stencilTest) {
                SDL_SetGPUStencilReference(pass, static_cast<Uint8>(states.stencilReference));
            }
            if (states.blend) {
                float constant[4];
                colourToFloats(states.blendColour, constant);
                SDL_SetGPUBlendConstants(
                    pass, SDL_FColor{constant[0], constant[1], constant[2], constant[3]});
            }
            SDL_BindGPUFragmentSamplers(pass, 0, prepared.textures, kTextureStages);
            const CombinerUniforms combiners =
                combinerUniforms(batch.settings.pixelShader.get(), states, batch.settings.fog);
            SDL_PushGPUFragmentUniformData(commands, 0, &combiners, sizeof(combiners));
            if (runsProgram) {
                SDL_PushGPUVertexUniformData(commands, 0, &prepared.program,
                                             sizeof(prepared.program));
                screenUniformsSet = false;
                SDL_DrawGPUIndexedPrimitives(pass, prepared.indexCount, 1, prepared.firstIndex, 0,
                                             0);
            } else {
                if (!screenUniformsSet) {
                    SDL_PushGPUVertexUniformData(commands, 0, &screenUniforms,
                                                 sizeof(screenUniforms));
                    screenUniformsSet = true;
                }
                drawReadyMadeVertices(pass, prepared);
            }
        }
        SDL_EndGPURenderPass(pass);
    }

    // ---- Visibility tests ----
    //
    // A draw that is part of one of the game's visibility tests is drawn once
    // more, before its normal drawing, into a picture of its own
    // (visibility_) against the depth drawn so far. The part of that picture
    // the draw can reach is then read back, and once the GPU has finished,
    // its marked pixels are counted and handed to the game
    // (reportVisibilityTestPixels).

    struct VisibilityDownload {
        std::uint32_t number = 0; // VisibilityTest::number.
        SDL_GPUTransferBuffer* transfer = nullptr;
        Uint32 pixelCount = 0; // In the transfer buffer, 4 bytes each.
    };
    struct PendingDownloads {
        SDL_GPUFence* fence = nullptr; // Signalled when the GPU has finished.
        std::vector<VisibilityDownload> downloads;
    };

    SDL_GPUGraphicsPipeline* visibilityPipelineFor(const RenderStates& states) {
        const RenderStates key = pipelineKey(states);
        auto found = visibilityPipelines_.find(key);
        if (found != visibilityPipelines_.end()) {
            return found->second;
        }
        // Kept even if null, so that it is not tried again.
        SDL_GPUGraphicsPipeline* pipeline = makePipeline(key, true, nullptr, nullptr, true);
        visibilityPipelines_.emplace(key, pipeline);
        return pipeline;
    }

    // Draws a batch's vertices worked out on the processor. SDL's Direct3D 12
    // drawer takes the distance between vertices from the pipeline in use
    // when the vertex buffer is first used after being bound. After a draw of
    // the game's programs, which reads no vertex buffer, that distance is 0
    // and every vertex would be the first. So the buffer is bound again for
    // each batch, starting at the batch's first vertex: a new place, which
    // makes SDL set it up again with this pipeline's distance.
    void drawReadyMadeVertices(SDL_GPURenderPass* pass, const PreparedBatch& prepared) {
        const SDL_GPUBufferBinding binding{
            vertexBuffer_.buffer, static_cast<Uint32>(prepared.firstVertex * sizeof(GpuVertex))};
        SDL_BindGPUVertexBuffers(pass, 0, &binding, 1);
        SDL_DrawGPUPrimitives(pass, prepared.vertexCount, 1, 0, 0);
    }

    // Ends the picture's pass, counts the draw's pixels as above, and
    // returns the picture's pass started again (null if that failed).
    SDL_GPURenderPass* countVisiblePixels(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* pass,
                                          const Batch& batch, const PreparedBatch& prepared) {
        const VisibilityTest& test = batch.settings.visibilityTest;
        if (visibilityShader_ == nullptr) {
            return pass;
        }
        SDL_GPUGraphicsPipeline* pipeline = visibilityPipelineFor(batch.settings.states);
        const Uint32 width = static_cast<Uint32>(pictureWidth()) * pictureScale_;
        const Uint32 height = kGameHeight * pictureScale_;
        if (visibility_ == nullptr) {
            visibility_ = makeTexture(width, height, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
        }
        if (pipeline == nullptr || visibility_ == nullptr) {
            return pass;
        }

        // The part of the picture the draw can reach, in the picture's pixels.
        // The tests belong to the 3D scene, which is stretched on wide screens.
        const float scale = static_cast<float>(pictureScale_);
        auto toPicture = [scale](float gamePixels, Uint32 limit) {
            return static_cast<Uint32>(
                std::clamp(gamePixels * scale, 0.0f, static_cast<float>(limit)));
        };
        auto stretched = [](float x) {
            return (x - kGameWidth / 2.0f) * sceneStretch() +
                   static_cast<float>(pictureWidth()) / 2.0f;
        };
        const Uint32 left = toPicture(std::floor(stretched(test.left)), width);
        const Uint32 top = toPicture(std::floor(test.top), height);
        const Uint32 right = toPicture(std::ceil(stretched(test.right)), width);
        const Uint32 bottom = toPicture(std::ceil(test.bottom), height);
        if (right <= left || bottom <= top) {
            reportVisibilityTestPixels(test.number, 0); // Off the screen.
            return pass;
        }

        SDL_EndGPURenderPass(pass);
        SDL_GPUColorTargetInfo colour{};
        colour.texture = visibility_;
        colour.load_op = SDL_GPU_LOADOP_CLEAR;
        colour.clear_color = SDL_FColor{0, 0, 0, 0};
        colour.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPUDepthStencilTargetInfo depth{};
        depth.texture = depth_;
        depth.load_op = SDL_GPU_LOADOP_LOAD;
        depth.store_op = SDL_GPU_STOREOP_STORE;
        depth.stencil_load_op = hasStencil_ ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_DONT_CARE;
        depth.stencil_store_op = hasStencil_ ? SDL_GPU_STOREOP_STORE : SDL_GPU_STOREOP_DONT_CARE;
        SDL_GPURenderPass* testPass = SDL_BeginGPURenderPass(commands, &colour, 1, &depth);
        if (testPass != nullptr) {
            bindFrameBuffers(testPass);
            SDL_BindGPUGraphicsPipeline(testPass, pipeline);
            SDL_PushGPUVertexUniformData(commands, 0, &prepared.program, sizeof(prepared.program));
            SDL_DrawGPUIndexedPrimitives(testPass, prepared.indexCount, 1, prepared.firstIndex, 0,
                                         0);
            SDL_EndGPURenderPass(testPass);
        }

        VisibilityDownload download;
        download.number = test.number;
        download.pixelCount = (right - left) * (bottom - top);
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        info.size = download.pixelCount * 4;
        download.transfer = SDL_CreateGPUTransferBuffer(device_, &info);
        if (download.transfer != nullptr) {
            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
            SDL_GPUTextureRegion source{};
            source.texture = visibility_;
            source.x = left;
            source.y = top;
            source.w = right - left;
            source.h = bottom - top;
            source.d = 1;
            SDL_GPUTextureTransferInfo destination{};
            destination.transfer_buffer = download.transfer;
            SDL_DownloadFromGPUTexture(copy, &source, &destination);
            SDL_EndGPUCopyPass(copy);
            recordedDownloads_.push_back(download);
        }
        return beginPicturePass(commands, nullptr, false);
    }

    // Counts the marked pixels of finished downloads and hands the counts
    // over, in the game's pixels.
    void countDownloads(std::vector<VisibilityDownload>& downloads) {
        // The game counts in its own pixels; the 3D scene is stretched on wide
        // screens, so each of its pixels covers more of the picture.
        const double picturePixelsPerGamePixel =
            static_cast<double>(pictureScale_) * pictureScale_ * sceneStretch();
        for (const VisibilityDownload& download : downloads) {
            const auto* pixels = static_cast<const std::uint8_t*>(
                SDL_MapGPUTransferBuffer(device_, download.transfer, false));
            if (pixels == nullptr) {
                continue;
            }
            std::uint64_t marked = 0;
            for (Uint32 i = 0; i < download.pixelCount; ++i) {
                marked += pixels[i * 4] != 0 ? 1 : 0; // Red is 1 where marked.
            }
            SDL_UnmapGPUTransferBuffer(device_, download.transfer);
            const double gamePixels = static_cast<double>(marked) / picturePixelsPerGamePixel;
            reportVisibilityTestPixels(download.number,
                                       static_cast<std::uint64_t>(std::llround(gamePixels)));
        }
        releaseDownloads(downloads);
    }

    void releaseDownloads(std::vector<VisibilityDownload>& downloads) {
        for (const VisibilityDownload& download : downloads) {
            SDL_ReleaseGPUTransferBuffer(device_, download.transfer);
        }
        downloads.clear();
    }

    // Counts the downloads of frames the GPU has finished.
    void countFinishedDownloads() {
        for (auto pending = pendingDownloads_.begin(); pending != pendingDownloads_.end();) {
            if (SDL_QueryGPUFence(device_, pending->fence)) {
                SDL_ReleaseGPUFence(device_, pending->fence);
                countDownloads(pending->downloads);
                pending = pendingDownloads_.erase(pending);
            } else {
                ++pending;
            }
        }
    }

    // The width and height the game picture is shown at in the window: as
    // large as fits, at its own shape (4:3 or wider).
    static std::pair<Uint32, Uint32> shownPictureSize(Uint32 windowWidth, Uint32 windowHeight) {
        const auto pictureWidthInGamePixels = static_cast<float>(pictureWidth());
        const float scale = std::min(static_cast<float>(windowWidth) / pictureWidthInGamePixels,
                                     static_cast<float>(windowHeight) / kGameHeight);
        return {static_cast<Uint32>(std::lround(pictureWidthInGamePixels * scale)),
                std::max<Uint32>(1, static_cast<Uint32>(std::lround(kGameHeight * scale)))};
    }

    // Shows the game picture in the window at its own shape (4:3 or wider),
    // with black bars, through the game's gamma ramp if it has set one.
    void copyPictureToWindow(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* window,
                             Uint32 windowWidth, Uint32 windowHeight, const GammaRamp* gammaRamp) {
        const auto [width, height] = shownPictureSize(windowWidth, windowHeight);
        const Uint32 left = (windowWidth - width) / 2;
        const Uint32 top = (windowHeight - height) / 2;
        const Uint32 shownLevel = pictureLevels_ - 1;

        SDL_GPUGraphicsPipeline* pipeline = gammaRamp != nullptr ? windowPipeline() : nullptr;
        if (pipeline != nullptr && shownLevel > 0 && shownLevelSampler_ == nullptr) {
            pipeline = nullptr; // No sampler for the level: copied as it is.
        }
        if (pipeline == nullptr) {
            SDL_GPUBlitInfo blit{};
            blit.source.texture = picture_;
            blit.source.mip_level = shownLevel;
            blit.source.w = static_cast<Uint32>(pictureWidth()) * pictureScale_ >> shownLevel;
            blit.source.h = kGameHeight * pictureScale_ >> shownLevel;
            blit.destination.texture = window;
            blit.destination.x = left;
            blit.destination.y = top;
            blit.destination.w = width;
            blit.destination.h = height;
            blit.load_op = SDL_GPU_LOADOP_CLEAR; // Black bars.
            blit.clear_color = SDL_FColor{0, 0, 0, 1};
            blit.filter = SDL_GPU_FILTER_LINEAR;
            SDL_BlitGPUTexture(commands, &blit);
            return;
        }

        SDL_GPUColorTargetInfo colour{};
        colour.texture = window;
        colour.load_op = SDL_GPU_LOADOP_CLEAR; // Black bars.
        colour.clear_color = SDL_FColor{0, 0, 0, 1};
        colour.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &colour, 1, nullptr);
        if (pass == nullptr) {
            logGpuError("Could not show the picture");
            return;
        }
        const SDL_GPUViewport viewport{static_cast<float>(left),
                                       static_cast<float>(top),
                                       static_cast<float>(width),
                                       static_cast<float>(height),
                                       0.0f,
                                       1.0f};
        SDL_SetGPUViewport(pass, &viewport);
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        const SDL_GPUTextureSamplerBinding binding{picture_, shownLevel > 0 ? shownLevelSampler_
                                                                            : pictureSampler_};
        SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
        // The ramp as window.frag.hlsl reads it: red, green and blue from 0
        // to 1 for each brightness.
        constexpr std::size_t kGreen = 256;
        constexpr std::size_t kBlue = 512;
        float ramp[256][4];
        for (std::size_t brightness = 0; brightness < 256; ++brightness) {
            ramp[brightness][0] = static_cast<float>((*gammaRamp)[brightness]) / 255.0f;
            ramp[brightness][1] = static_cast<float>((*gammaRamp)[kGreen + brightness]) / 255.0f;
            ramp[brightness][2] = static_cast<float>((*gammaRamp)[kBlue + brightness]) / 255.0f;
            ramp[brightness][3] = 1.0f;
        }
        SDL_PushGPUFragmentUniformData(commands, 0, ramp, sizeof(ramp));
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
    }

    // The pipeline that shows the picture through the gamma ramp, made the
    // first time it is needed for the window's picture format. Null if it
    // cannot be made.
    SDL_GPUGraphicsPipeline* windowPipeline() {
        const SDL_GPUTextureFormat format = SDL_GetGPUSwapchainTextureFormat(device_, window_);
        if (windowPipeline_ != nullptr && format == windowFormat_) {
            return windowPipeline_;
        }
        if (windowVertexShader_ == nullptr || windowPixelShader_ == nullptr ||
            (windowFormat_ == format && windowPipeline_ == nullptr)) {
            return nullptr; // Tried already, or no shaders.
        }
        SDL_ReleaseGPUGraphicsPipeline(device_, windowPipeline_);
        windowFormat_ = format;
        SDL_GPUColorTargetDescription target{};
        target.format = format;
        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = windowVertexShader_;
        info.fragment_shader = windowPixelShader_;
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        info.target_info.color_target_descriptions = &target;
        info.target_info.num_color_targets = 1;
        windowPipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &info);
        if (windowPipeline_ == nullptr) {
            logGpuError("Could not make the pipeline for the gamma ramp");
        }
        return windowPipeline_;
    }

    void submitAndSaveScreenshot(SDL_GPUCommandBuffer* commands, const char* fileName) {
        const Uint32 width = static_cast<Uint32>(pictureWidth()) * pictureScale_;
        const Uint32 height = kGameHeight * pictureScale_;
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        info.size = width * height * 4;
        SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device_, &info);
        if (transfer == nullptr) {
            SDL_SubmitGPUCommandBuffer(commands);
            return;
        }
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        SDL_GPUTextureRegion source{};
        source.texture = picture_;
        source.w = width;
        source.h = height;
        source.d = 1;
        SDL_GPUTextureTransferInfo destination{};
        destination.transfer_buffer = transfer;
        SDL_DownloadFromGPUTexture(copy, &source, &destination);
        SDL_EndGPUCopyPass(copy);

        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
        if (fence != nullptr) {
            SDL_WaitForGPUFences(device_, true, &fence, 1);
            SDL_ReleaseGPUFence(device_, fence);
            if (void* pixels = SDL_MapGPUTransferBuffer(device_, transfer, false)) {
                SDL_Surface* surface = SDL_CreateSurfaceFrom(
                    static_cast<int>(width), static_cast<int>(height), SDL_PIXELFORMAT_RGBA32,
                    pixels, static_cast<int>(width * 4));
                if (surface != nullptr) {
                    SDL_SaveBMP(surface, fileName);
                    SDL_DestroySurface(surface);
                }
                SDL_UnmapGPUTransferBuffer(device_, transfer);
            }
        }
        SDL_ReleaseGPUTransferBuffer(device_, transfer);
    }

    // Writes the window's timings to the log every few seconds.
    void logStatisticsIfDue() {
        WindowStatistics& s = statistics_;
        const Clock::time_point now = Clock::now();
        if (now - s.intervalStart < kStatisticsInterval || s.frames == 0) {
            return;
        }
        const double seconds = std::chrono::duration<double>(now - s.intervalStart).count();
        const auto frames = static_cast<double>(s.frames);
        char text[640];
        std::snprintf(
            text, sizeof(text),
            "%.0f frames shown a second (ms per frame: waiting for the screen and GPU "
            "%.1f, preparing %.1f, recording %.1f, submitting %.1f). Per frame: %.0f batches "
            "(%.0f with shaders of their own), %.0f program draws, %.0f corners, %.0f KB of data, "
            "%.1f texture uploads (%.0f KB); %zu textures on the GPU. Slowest frame %.0f ms; "
            "%llu new pipelines took %.0f ms in all",
            frames / seconds, s.waitingForScreen / frames, s.preparing / frames,
            s.recording / frames, s.submitting / frames, static_cast<double>(s.batches) / frames,
            static_cast<double>(s.ownShaderDraws) / frames,
            static_cast<double>(s.programDraws) / frames, static_cast<double>(s.corners) / frames,
            static_cast<double>(s.dataBytes) / frames / 1024.0,
            static_cast<double>(s.textureUploads) / frames,
            static_cast<double>(s.textureBytes) / frames / 1024.0, textures_.size(), s.slowestFrame,
            static_cast<unsigned long long>(s.newPipelines), s.makingPipelines);
        retricky::core::logInfo("window", text);
        s = WindowStatistics{};
    }

    void removeUnusedTextures(std::uint64_t frameNumber) {
        for (auto entry = textures_.begin(); entry != textures_.end();) {
            // A texture whose picture only this drawer still holds has been
            // replaced by the game (its contents changed), so it is never
            // drawn again.
            const bool replaced =
                entry->second.image.use_count() == 1 && entry->second.lastUsedFrame != frameNumber;
            if (replaced || frameNumber - entry->second.lastUsedFrame > kTextureUnusedFrames) {
                SDL_ReleaseGPUTexture(device_, entry->second.texture);
                entry = textures_.erase(entry);
            } else {
                ++entry;
            }
        }
    }

    // RGBA, one byte each, as TextureImage holds its pixels.
    static constexpr SDL_GPUTextureFormat kPictureFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    // The widest picture drawn: the largest texture Direct3D 12 and most
    // Vulkan GPUs can make.
    static constexpr Uint32 kLargestPicture = 16384;
    static constexpr Uint32 kMostPictureLevels = 8;

    SDL_GPUDevice* device_;
    SDL_Window* window_;
    std::string description_;
    SDL_GPUTextureFormat depthFormat_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    bool hasStencil_ = false;
    SDL_GPUShader* vertexShader_ = nullptr;
    SDL_GPUShader* fragmentShader_ = nullptr;
    SDL_GPUShader* programVertexShader_ = nullptr; // Runs the game's vertex programs.
    SDL_GPUShader* visibilityShader_ = nullptr;    // Marks visibility test pixels.
    std::map<RenderStates, SDL_GPUGraphicsPipeline*, PipelineKeyLess> pipelines_;
    std::map<RenderStates, SDL_GPUGraphicsPipeline*, PipelineKeyLess> visibilityPipelines_;
    std::map<RenderStates, SDL_GPUGraphicsPipeline*, PipelineKeyLess> programPipelines_;
    // The vertex programs' own shaders, if this PC can compile them.
    std::unique_ptr<ProgramShaderCache> programShaders_;
    std::map<OwnShaderPipelineKey, SDL_GPUGraphicsPipeline*, OwnShaderPipelineKeyLess>
        ownShaderPipelines_;
    int newOwnShaderPipelines_ = 0;            // Made this frame.
    SDL_GPUSampler* sampler_ = nullptr;        // Untextured draws: anything will do.
    SDL_GPUSampler* pictureSampler_ = nullptr; // Full-screen pictures: clamp.
    // Game textures, by the way the game reads them (see samplerFor).
    std::map<SamplerKey, SDL_GPUSampler*> samplers_;

    // Showing the game picture in the window through the game's gamma ramp
    // (window.vert.hlsl and window.frag.hlsl). Without them the picture is
    // copied as it is.
    SDL_GPUShader* windowVertexShader_ = nullptr;
    SDL_GPUShader* windowPixelShader_ = nullptr;
    SDL_GPUGraphicsPipeline* windowPipeline_ = nullptr;
    SDL_GPUTextureFormat windowFormat_ = SDL_GPU_TEXTUREFORMAT_INVALID;

    SDL_GPUTexture* picture_ = nullptr;    // The game picture being drawn.
    SDL_GPUTexture* depth_ = nullptr;      // Its depth buffer.
    SDL_GPUTexture* visibility_ = nullptr; // Visibility test draws mark their pixels here.
    Uint32 pictureScale_ = 0;
    Uint32 pictureLevels_ = 1;                          // 1, or more when shrunk to be shown.
    SDL_GPUSampler* shownLevelSampler_ = nullptr;       // Reads the level that is shown.
    std::vector<VisibilityDownload> recordedDownloads_; // In this frame's commands.
    std::vector<PendingDownloads> pendingDownloads_;    // Waiting for the GPU.

    SDL_GPUTexture* white_ = nullptr; // Used by untextured draws.
    std::map<const TextureImage*, UploadedTexture> textures_;
    SDL_GPUTexture* fullScreen_ = nullptr;
    Uint32 fullScreenWidth_ = 0;
    Uint32 fullScreenHeight_ = 0;
    std::shared_ptr<const TextureImage> fullScreenImage_;
    WindowStatistics statistics_;

    // The frame's drawing data, gathered by prepare() and uploaded each frame.
    std::vector<PreparedBatch> prepared_;
    std::vector<GpuVertex> vertices_; // Ready-made vertices.
    FrameBuffer vertexBuffer_;
    std::vector<std::byte> frameData_; // Programs, constants and vertex data.
    FrameBuffer frameDataBuffer_;
    std::vector<std::uint32_t> indices_; // Triangles of draws that run programs.
    FrameBuffer indexBuffer_;
    // Where each program's instructions and each set of constants are in
    // the frame data.
    std::map<const void*, Uint32> frameInstructions_;
    std::map<const void*, Uint32> frameConstants_;
};

} // namespace

std::unique_ptr<FrameDrawer> createGpuDrawer(SDL_Window* window) {
    SDL_GPUDevice* device = SDL_CreateGPUDevice(
        SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_MSL, false,
        nullptr);
    if (device == nullptr) {
        retricky::core::logInfo("window", std::string("No GPU device: ") + SDL_GetError());
        return nullptr;
    }
    if (!SDL_ClaimWindowForGPUDevice(device, window)) {
        retricky::core::logInfo("window", std::string("The GPU cannot draw in the window: ") +
                                              SDL_GetError());
        SDL_DestroyGPUDevice(device);
        return nullptr;
    }
    auto drawer = std::make_unique<GpuDrawer>(device, window);
    if (!drawer->start()) {
        return nullptr; // The destructor releases what was made.
    }
    return drawer;
}

} // namespace game_window
