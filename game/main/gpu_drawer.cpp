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

#include "card_memory.h"
#include "compiled_shaders.h"
#include "gpu_timer.h"
#include "large_picture_check.h"
#include "program_shader_cache.h"
#include "smaa_textures.h"
#include "steady_frame_rate.h"
#include "vertex_store.h"

#include "retricky/core/log.h"
#include "retricky/textures/bc7.h"
#include "retricky/textures/texture_file.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <tuple>
#include <unordered_map>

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
    double sendingTextures = 0; // Milliseconds, included in preparing.
    int slowPicturesLogged = 0;
    double slowestFrame = 0; // Milliseconds, from preparing to submitted.
    double cardWorking = 0;  // Milliseconds; how long the graphics card worked.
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
    Uint32 points = 0; // 1: the draw is a list of points.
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

// The game leaves blending on for almost everything and sets it to do nothing
// special. Blending makes the graphics card read the picture back, and write
// it even where nothing changes, so what amounts to no blending or to drawing
// nothing is said outright.
void leaveOutNeedlessBlending(RenderStates& states) {
    constexpr std::uint32_t kZero = 0;
    constexpr std::uint32_t kOne = 1;
    constexpr std::uint32_t kAdd = 0x8006;
    if (!states.blend || states.blendEquation != kAdd) {
        return;
    }

    if (states.blendSource == kOne && states.blendDestination == kZero) {
        states.blend = false; // The new colour takes the old one's place.
    } else if (states.blendSource == kZero && states.blendDestination == kOne) {
        states.blend = false; // The old colour stays: only the stencil or depth change.
        states.colourMask = 0;
    }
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
    leaveOutNeedlessBlending(states);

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
    SDL_GPUTextureFormat target; // What is drawn into.
};

struct OwnShaderPipelineKeyLess {
    bool operator()(const OwnShaderPipelineKey& a, const OwnShaderPipelineKey& b) const {
        if (a.vertexShader != b.vertexShader) {
            return std::less<SDL_GPUShader*>()(a.vertexShader, b.vertexShader);
        }
        if (a.pixelShader != b.pixelShader) {
            return std::less<SDL_GPUShader*>()(a.pixelShader, b.pixelShader);
        }
        if (a.target != b.target) {
            return a.target < b.target;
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
        SDL_ReleaseGPUTexture(device_, black_);
        SDL_ReleaseGPUTexture(device_, previousPicture_);
        SDL_ReleaseGPUTexture(device_, picture_);
        SDL_ReleaseGPUTexture(device_, wholePicture_);
        SDL_ReleaseGPUTexture(device_, depth_);

        for (FrameBuffer* buffer : {&vertexBuffer_, &frameDataBuffer_, &indexBuffer_}) {
            SDL_ReleaseGPUBuffer(device_, buffer->buffer);
            SDL_ReleaseGPUTransferBuffer(device_, buffer->upload);
        }

        SDL_ReleaseGPUTransferBuffer(device_, textureUpload_);
        SDL_ReleaseGPUSampler(device_, sampler_);
        SDL_ReleaseGPUSampler(device_, pictureSampler_);
        for (auto& entry : samplers_) {
            SDL_ReleaseGPUSampler(device_, entry.second);
        }

        SDL_ReleaseGPUGraphicsPipeline(device_, windowPipeline_);
        SDL_ReleaseGPUGraphicsPipeline(device_, shrinkPipeline_);
        SDL_ReleaseGPUShader(device_, windowVertexShader_);
        SDL_ReleaseGPUShader(device_, windowPixelShader_);
        releaseShadowTextures();
        releaseSmaaTextures();
        SDL_ReleaseGPUTexture(device_, smaaArea_);
        SDL_ReleaseGPUTexture(device_, smaaSearch_);

        for (SmaaStep& step : smaaSteps_) {
            SDL_ReleaseGPUGraphicsPipeline(device_, step.pipeline);
            SDL_ReleaseGPUShader(device_, step.vertexShader);
            SDL_ReleaseGPUShader(device_, step.pixelShader);
        }

        for (ShadowStep& step : shadowSteps_) {
            SDL_ReleaseGPUGraphicsPipeline(device_, step.pipeline);
            SDL_ReleaseGPUShader(device_, step.shader);
        }

        for (auto* pipelines :
             {&pipelines_, &programPipelines_, &maskPipelines_, &programMaskPipelines_}) {
            for (auto& entry : *pipelines) {
                SDL_ReleaseGPUGraphicsPipeline(device_, entry.second);
            }
        }

        for (auto& entry : ownShaderPipelines_) {
            SDL_ReleaseGPUGraphicsPipeline(device_, entry.second);
        }

        gpuTimer_.reset(); // Stops watching the fences.
        SDL_WaitForGPUIdle(device_);
        for (PendingDownloads& pending : pendingDownloads_) {
            releaseDownloads(pending.downloads);
        }

        pendingDownloads_.clear(); // Releases their fences while there is a device.
        releaseDownloads(recordedDownloads_);
        for (auto& entry : visibilityPipelines_) {
            SDL_ReleaseGPUGraphicsPipeline(device_, entry.second);
        }

        SDL_ReleaseGPUTexture(device_, visibility_);
        SDL_ReleaseGPUTexture(device_, menuTexture_);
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
        choosePresentMode();
        if (!chooseDepthFormat() || !makeShaders() || !makeSamplers() ||
            pipelineFor(RenderStates{}, false) == nullptr) {
            return false;
        }

        white_ = makeTexture(1, 1, SDL_GPU_TEXTUREUSAGE_SAMPLER);
        black_ = makeTexture(1, 1, SDL_GPU_TEXTUREUSAGE_SAMPLER);
        if (white_ == nullptr || black_ == nullptr) {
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

        textureUpload_ = makeUploadBuffer(kTextureUploadRoom); // Null: each texture makes its own.
        const std::uint32_t whitePixel = 0xFFFFFFFF;
        SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device_);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        uploadPixels(copy, white_, &whitePixel, 1, 1);
        const std::uint32_t blackPixel = 0;
        uploadPixels(copy, black_, &blackPixel, 1, 1);
        SDL_EndGPUCopyPass(copy);
        SDL_SubmitGPUCommandBuffer(commands);

        // For example "SDL GPU (direct3d12, NVIDIA GeForce RTX 3070, mailbox)".
        description_ = std::string("SDL GPU (") + SDL_GetGPUDeviceDriver(device_);
        const char* gpuName = SDL_GetStringProperty(SDL_GetGPUDeviceProperties(device_),
                                                    SDL_PROP_GPU_DEVICE_NAME_STRING, nullptr);
        if (gpuName != nullptr) {
            description_ += std::string(", ") + gpuName;
        }

        if (std::strcmp(SDL_GetGPUDeviceDriver(device_), "direct3d12") == 0) {
            cardMemory_ = CardMemory::forCard(gpuName);
        }

        description_ += std::string(", ") + presentModeName_ + ")";
        const bool hdTextures = SDL_GPUTextureSupportsFormat(
            device_, kHdTextureFormat, SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_SAMPLER);
        setHdTexturesSupported(hdTextures);
        if (!hdTextures) {
            retricky::core::logInfo("window", "The graphics card cannot show HD textures");
        }

        return true;
    }

    void draw(const Frame& frame, std::uint64_t frameNumber, const char* screenshotFile) override {
        drawPicture(frame, frameNumber, screenshotFile, false);
    }

    void drawMoved(const Frame& frame, std::uint64_t frameNumber,
                   const char* screenshotFile) override {
        drawPicture(frame, frameNumber, screenshotFile, true);
    }

    const char* description() const override {
        return description_.c_str();
    }

    PictureTimes lastPictureTimes() const override {
        PictureTimes times = lastTimes_;
        times.width = static_cast<int>(pictureWidthPixels_);
        times.height = static_cast<int>(pictureHeightPixels_);
        return times;
    }

    std::string memoryInUse() const override {
        return cardMemory_ ? cardMemory_->describe() : "";
    }

    bool runsVertexPrograms() const override {
        return programVertexShader_ != nullptr;
    }

    void showMenu(const SDL_Surface* menu, int number) override {
        menuChanged_ = menuChanged_ || number != menuNumber_;
        menu_ = menu;
        menuNumber_ = number;
    }

  private:
    // Chooses how finished pictures reach the screen.
    void choosePresentMode() {
        presentModeIsFor_ = {verticalSyncOn(), showsPicturesInBetween()};

        // For pictures in between the game's, vsync: the time each is drawn for
        // must keep step with the screen, which only vsync waits for.
        // Otherwise mailbox: it shows the newest finished frame at each screen refresh, without
        // tearing. Unlike plain vsync, a frame that takes the GPU a little longer
        // than one refresh does not have to wait for the refresh after next, so
        // the frame rate does not drop straight to half the refresh rate.
        // With vertical sync off, frames are shown at once, where the PC can.
        SDL_GPUPresentMode presentMode = SDL_GPU_PRESENTMODE_VSYNC;
        presentModeName_ = "vsync";

        if (!verticalSyncOn() &&
            SDL_WindowSupportsGPUPresentMode(device_, window_, SDL_GPU_PRESENTMODE_IMMEDIATE)) {
            presentMode = SDL_GPU_PRESENTMODE_IMMEDIATE;
            presentModeName_ = "no vsync";
        } else if (!(verticalSyncOn() && showsPicturesInBetween()) &&
                   SDL_WindowSupportsGPUPresentMode(device_, window_,
                                                    SDL_GPU_PRESENTMODE_MAILBOX)) {
            presentMode = SDL_GPU_PRESENTMODE_MAILBOX;
            presentModeName_ = "mailbox";
        }

        SDL_SetGPUSwapchainParameters(device_, window_, SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
                                      presentMode);
    }

    // moved: this is the frame drawn last, with what is in it moved.
    void drawPicture(const Frame& frame, std::uint64_t frameNumber, const char* screenshotFile,
                     bool moved) {
        const Clock::time_point waitStart = Clock::now();
        if (presentModeIsFor_ != std::pair{verticalSyncOn(), showsPicturesInBetween()}) {
            choosePresentMode();
            retricky::core::logInfo("window", std::string("Now shown with ") + presentModeName_);
        }

        if (steadyFrameRate_.chosenScale() != renderScale() || !steadyFrameRateOn()) {
            steadyFrameRate_ = SteadyFrameRate(renderScale()); // Starts again from there.
        }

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
        const WindowStatistics before = statistics_;
        textureUploadUsed_ = 0;
        if (!moved || !prepareMoved(commands, frame)) {
            prepare(commands, frame, frameNumber);
        }

        const Clock::time_point recordStart = Clock::now();
        if (picture_ != nullptr) {
            for (const PicturePart& part : parts_) {
                part_ = part;

                // The game reads each visibility test once, so they are
                // counted only the first time a frame is drawn.
                drawBatches(commands, frame, !moved);
                if (wholePicture_ != nullptr) {
                    putPartInPlace(commands);
                }
            }

            shown_ = wholePicture_ != nullptr
                         ? Shown{wholePicture_, pictureShownAt_.first, pictureShownAt_.second}
                         : Shown{picture_, pictureWidthPixels_, pictureHeightPixels_};
            keepPictureForNextFrame(commands);
            if (smoothEdges() && smaaReady(commands)) {
                smoothShownPicture(commands);
            }
        }

        if (window != nullptr && picture_ != nullptr) {
            copyPictureToWindow(commands, window, windowWidth, windowHeight, frame.gammaRamp.get());
            copyMenuToWindow(commands, window, windowWidth, windowHeight);
        }

        const Clock::time_point recordEnd = Clock::now();

        if (screenshotFile != nullptr && picture_ != nullptr) {
            // Waits for the GPU.
            submitAndSaveScreenshot(commands, screenshotFile, frame.gammaRamp.get(),
                                    shownPictureSize(windowWidth, windowHeight));
            countDownloads(recordedDownloads_);
        } else {
            const SharedFence fence = submit(commands);
            if (fence && !recordedDownloads_.empty()) {
                pendingDownloads_.push_back({fence, std::move(recordedDownloads_)});
            }
            releaseDownloads(recordedDownloads_); // Only if not moved.
            gpuTimer_->pictureHandedOver(fence, recordEnd);
        }
        if (!moved) {
            removeUnusedTextures(frameNumber);
        }

        const Clock::time_point drawEnd = Clock::now();
        const double cardWorking = gpuTimer_->takeWorkingTime();
        statistics_.cardWorking += cardWorking;
        lastTimes_.cardWorking = cardWorking;
        lastTimes_.waiting = millisecondsBetween(waitStart, prepareStart);
        lastTimes_.drawing = millisecondsBetween(prepareStart, drawEnd);
        keepFrameRateSteady(drawEnd, cardWorking);
        checkLargePicture(drawEnd, cardWorking);
        lastPictureShown_ = drawEnd;
        statistics_.waitingForScreen += millisecondsBetween(waitStart, prepareStart);
        statistics_.preparing += millisecondsBetween(prepareStart, recordStart);
        statistics_.recording += millisecondsBetween(recordStart, recordEnd);
        statistics_.submitting += millisecondsBetween(recordEnd, drawEnd);
        statistics_.slowestFrame =
            std::max(statistics_.slowestFrame, millisecondsBetween(prepareStart, drawEnd));
        ++statistics_.frames;
        logIfSlow(before);
        logStatisticsIfDue();
    }

    // Says in the log what a picture that took long was made of, for the first
    // few of each interval. before: the statistics without the picture.
    void logIfSlow(const WindowStatistics& before) {
        constexpr double kSlow = 20; // Milliseconds.
        constexpr int kMostLogged = 5;

        if (lastTimes_.drawing < kSlow || statistics_.slowPicturesLogged >= kMostLogged) {
            return;
        }

        const WindowStatistics& now = statistics_;
        ++statistics_.slowPicturesLogged;
        char text[320];
        std::snprintf(
            text, sizeof(text),
            "Slow picture: %.1f ms (preparing %.1f, of which textures %.1f; recording %.1f, of "
            "which new pipelines %.1f; submitting %.1f). %llu texture uploads (%llu KB), %llu KB "
            "of data, %zu parts; waited %.1f ms before",
            lastTimes_.drawing, now.preparing - before.preparing,
            now.sendingTextures - before.sendingTextures, now.recording - before.recording,
            now.makingPipelines - before.makingPipelines, now.submitting - before.submitting,
            static_cast<unsigned long long>(now.textureUploads - before.textureUploads),
            static_cast<unsigned long long>((now.textureBytes - before.textureBytes) / 1024),
            static_cast<unsigned long long>((now.dataBytes - before.dataBytes) / 1024),
            parts_.size(), lastTimes_.waiting);
        retricky::core::logInfo("window", text);
    }

    // Hands the commands to the graphics card. The fence is signalled when it
    // has carried them out; null if that went wrong.
    SharedFence submit(SDL_GPUCommandBuffer* commands) {
        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
        if (fence == nullptr) {
            logGpuError("Could not hand a frame to the graphics card");
            return nullptr;
        }
        return SharedFence(fence, [device = device_](SDL_GPUFence* finished) {
            SDL_ReleaseGPUFence(device, finished);
        });
    }

    // Lowers the render scale if the graphics card cannot keep up (see
    // steady_frame_rate.h). The next picture is then made at the new scale.
    void keepFrameRateSteady(Clock::time_point now, double cardWorking) {
        const double sinceLast = millisecondsBetween(lastPictureShown_, now);
        const int before = steadyFrameRate_.scale();
        if (!steadyFrameRateOn() ||
            !steadyFrameRate_.pictureShown(sinceLast, cardWorking, wantedPictureTime())) {
            return;
        }
        const int scale = steadyFrameRate_.scale();
        retricky::core::logInfo(
            "window", scale < before
                          ? "The graphics card cannot keep up: render scale lowered from " +
                                std::to_string(before) + "% to " + std::to_string(scale) + "%"
                          : "Trying a render scale of " + std::to_string(scale) + "% again");
    }

    // Draws the picture in smaller parts if the graphics card turns out to be
    // very slow with large ones (see large_picture_check.h).
    void checkLargePicture(Clock::time_point now, double cardWorking) {
        if (std::uint64_t{pictureWidthPixels_} * pictureHeightPixels_ <=
            LargePictureCheck::kSmallPart) {
            return; // It is one part either way.
        }

        if (!largePictureCheck_.pictureShown(millisecondsBetween(lastPictureShown_, now),
                                             cardWorking)) {
            return;
        }

        if (largePictureCheck_.smallerIsFaster()) {
            retricky::core::logInfo("window", "Smaller parts are much faster: kept");
        } else if (largePictureCheck_.wantsSmaller()) {
            retricky::core::logInfo("window", "The graphics card is very slow with this picture: "
                                              "trying to draw it in smaller parts");
        } else {
            retricky::core::logInfo("window", "Smaller parts are not much faster: back to "
                                              "larger ones");
        }
    }

    // The time one picture may take, in milliseconds, for as many pictures a
    // second as are wanted: up to the limit, and no more than the screen shows.
    double wantedPictureTime() const {
        constexpr double kUsualRefreshRate = 60; // If the screen does not tell.
        const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_));
        double picturesASecond = mode != nullptr && mode->refresh_rate > 0
                                     ? static_cast<double>(mode->refresh_rate)
                                     : kUsualRefreshRate;
        const int limit = frameRateLimit();
        if (limit != kNoFrameRateLimit) {
            picturesASecond = std::min(picturesASecond, static_cast<double>(limit));
        }
        return 1000.0 / picturesASecond;
    }

    struct UploadedTexture {
        std::shared_ptr<const TextureImage> image; // Keeps the key alive.
        SDL_GPUTexture* texture = nullptr;
        std::uint64_t lastUsedFrame = 0;
        // For one that is sent in parts: what comes next. Past the last level,
        // all of it is there.
        Uint32 nextLevel = 0;
        Uint32 nextRow = 0;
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

    // A GPU buffer that gets new data every frame, with the transfer buffer
    // that brings it.
    struct FrameBuffer {
        SDL_GPUBuffer* buffer = nullptr;
        SDL_GPUTransferBuffer* upload = nullptr;
        Uint32 capacity = 0;
        Uint32 uploadCapacity = 0;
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

        // Without these, shadows keep their hard edges.
        shadowSteps_[kShadowBlur].shader = makeShader(
            SDL_GPU_SHADERSTAGE_FRAGMENT,
            shaderCode(shadow_blur_frag_spv, shadow_blur_frag_dxil, shadow_blur_frag_msl), 1, 0);
        shadowSteps_[kShadowApply].shader = makeShader(
            SDL_GPU_SHADERSTAGE_FRAGMENT,
            shaderCode(shadow_apply_frag_spv, shadow_apply_frag_dxil, shadow_apply_frag_msl), 1, 0);

        // Without these, edges are not smoothed.
        auto vertex = [this](const ShaderCode& code) {
            return makeShader(SDL_GPU_SHADERSTAGE_VERTEX, code, 0, 0);
        };

        auto pixel = [this](const ShaderCode& code, Uint32 textures) {
            return makeShader(SDL_GPU_SHADERSTAGE_FRAGMENT, code, textures, 0);
        };

        smaaSteps_[kSmaaEdges] = {
            vertex(shaderCode(smaa_edges_vert_spv, smaa_edges_vert_dxil, smaa_edges_vert_msl)),
            pixel(shaderCode(smaa_edges_frag_spv, smaa_edges_frag_dxil, smaa_edges_frag_msl), 1),
            nullptr, SDL_GPU_TEXTUREFORMAT_R8G8_UNORM};
        smaaSteps_[kSmaaWeights] = {
            vertex(
                shaderCode(smaa_weights_vert_spv, smaa_weights_vert_dxil, smaa_weights_vert_msl)),
            pixel(shaderCode(smaa_weights_frag_spv, smaa_weights_frag_dxil, smaa_weights_frag_msl),
                  3),
            nullptr, kPictureFormat};
        smaaSteps_[kSmaaBlend] = {
            vertex(shaderCode(smaa_blend_vert_spv, smaa_blend_vert_dxil, smaa_blend_vert_msl)),
            pixel(shaderCode(smaa_blend_frag_spv, smaa_blend_frag_dxil, smaa_blend_frag_msl), 2),
            nullptr, kPictureFormat};
        return vertexShader_ != nullptr && fragmentShader_ != nullptr;
    }

    // The pipeline for a draw's render states, made the first time they are
    // used. Null if it cannot be made.
    // runsProgram: for draws whose vertex program the GPU runs
    // (program.vert.hlsl), else for ready-made vertices (screen.vert.hlsl).
    // target: the picture's format, or kMaskFormat to draw into the shadow mask.
    SDL_GPUGraphicsPipeline* pipelineFor(const RenderStates& states, bool runsProgram,
                                         SDL_GPUTextureFormat target = kPictureFormat) {
        auto& pipelines = target == kMaskFormat
                              ? (runsProgram ? programMaskPipelines_ : maskPipelines_)
                              : (runsProgram ? programPipelines_ : pipelines_);
        const RenderStates key = pipelineKey(states);

        auto found = pipelines.find(key);
        if (found != pipelines.end()) {
            return found->second;
        }

        SDL_GPUGraphicsPipeline* pipeline = timedMakePipeline(key, runsProgram, target);
        pipelines.emplace(key, pipeline);
        return pipeline;
    }

    // The pipeline for shaders written for the game's own, with these render
    // states. Null if it cannot be made, or not this frame.
    SDL_GPUGraphicsPipeline* ownShaderPipelineFor(const RenderStates& states, bool runsProgram,
                                                  SDL_GPUShader* vertexShader,
                                                  SDL_GPUShader* pixelShader,
                                                  SDL_GPUTextureFormat target) {
        const OwnShaderPipelineKey key{vertexShader, pixelShader, pipelineKey(states), target};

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
            timedMakePipeline(key.states, runsProgram, target, vertexShader, pixelShader);
        ownShaderPipelines_.emplace(key, pipeline);
        return pipeline;
    }

    // makePipeline, adding the time it takes to the statistics: the GPU
    // driver can take several milliseconds over a new pipeline, which shows
    // as a stutter.
    SDL_GPUGraphicsPipeline* timedMakePipeline(const RenderStates& states, bool runsProgram,
                                               SDL_GPUTextureFormat target,
                                               SDL_GPUShader* ownVertexShader = nullptr,
                                               SDL_GPUShader* ownPixelShader = nullptr) {
        const Clock::time_point start = Clock::now();
        SDL_GPUGraphicsPipeline* pipeline =
            makePipeline(states, runsProgram, target, ownVertexShader, ownPixelShader);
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
                                          SDL_GPUTextureFormat targetFormat,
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
        target.format = targetFormat;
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
        if (lastSampler_ != nullptr && key == lastSamplerKey_) {
            return lastSampler_; // Most stages are read in the same few ways.
        }
        lastSamplerKey_ = key;
        lastSampler_ = findOrMakeSampler(key);
        return lastSampler_;
    }

    SDL_GPUSampler* findOrMakeSampler(const SamplerKey& key) {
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

    // Copies uncompressed pixels into a texture (or one of its mip levels), as
    // part of a copy pass.
    void uploadPixels(SDL_GPUCopyPass* copy, SDL_GPUTexture* texture, const void* pixels,
                      Uint32 width, Uint32 height, Uint32 level = 0, Uint32 bytesPerPixel = 4) {
        uploadRows(copy, texture, pixels, {width * bytesPerPixel, height, width},
                   {width, height, level});
    }

    // How a texture's contents are laid out in memory.
    struct Rows {
        Uint32 bytes;  // Of one row.
        Uint32 count;  // How many rows.
        Uint32 pixels; // How many pixels one row is wide.
    };
    struct Level {
        Uint32 width;
        Uint32 height;
        Uint32 number;       // 0: the full size.
        Uint32 firstRow = 0; // Where the rows go, if they are only some of them.
    };

    // The same for contents of any format.
    //
    // Direct3D 12 wants each row to start at a multiple of 256 bytes, and SDL
    // makes one more buffer for contents that are laid out differently.
    // Making buffers takes long, and a texture has up to a dozen levels. So
    // the rows are laid out right here, in a buffer that is used for many.
    void uploadRows(SDL_GPUCopyPass* copy, SDL_GPUTexture* texture, const void* contents,
                    const Rows& rows, const Level& level) {
        const Uint32 paddedRow = roundedUp(rows.bytes, 256);
        const Uint32 size = roundedUp(paddedRow * rows.count, 512);
        const bool shared =
            textureUpload_ != nullptr && size <= kTextureUploadRoom - textureUploadUsed_;

        SDL_GPUTransferBuffer* transfer = shared ? textureUpload_ : makeUploadBuffer(size);
        if (transfer == nullptr) {
            return;
        }

        const Uint32 start = shared ? textureUploadUsed_ : 0;

        // The first texture of a picture asks for a copy of the buffer that the
        // graphics card is not reading any more.
        const bool cycle = shared && start == 0;
        auto* mapped = static_cast<std::byte*>(SDL_MapGPUTransferBuffer(device_, transfer, cycle));
        if (mapped != nullptr) {
            const auto* from = static_cast<const std::byte*>(contents);
            for (Uint32 row = 0; row < rows.count; ++row) {
                std::memcpy(mapped + start + std::size_t{row} * paddedRow,
                            from + std::size_t{row} * rows.bytes, rows.bytes);
            }

            SDL_UnmapGPUTransferBuffer(device_, transfer);

            SDL_GPUTextureTransferInfo source{};
            source.transfer_buffer = transfer;
            source.offset = start;
            source.pixels_per_row =
                static_cast<Uint32>(std::uint64_t{paddedRow} * rows.pixels / rows.bytes);
            SDL_GPUTextureRegion destination{};
            destination.texture = texture;
            destination.mip_level = level.number;
            destination.y = level.firstRow;
            destination.w = level.width;
            destination.h = level.height;
            destination.d = 1;
            SDL_UploadToGPUTexture(copy, &source, &destination, false);
        }

        if (shared) {
            textureUploadUsed_ += size;
        } else {
            SDL_ReleaseGPUTransferBuffer(device_, transfer); // Once the GPU has finished with it.
        }
    }

    static constexpr Uint32 roundedUp(Uint32 number, Uint32 step) {
        return (number + step - 1) / step * step;
    }

    SDL_GPUTransferBuffer* makeUploadBuffer(Uint32 size) {
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        info.size = size;
        SDL_GPUTransferBuffer* buffer = SDL_CreateGPUTransferBuffer(device_, &info);
        if (buffer == nullptr) {
            logGpuError("Could not make room to upload a texture");
        }
        return buffer;
    }

    // Copies all levels of an HD texture into a texture.
    void uploadHdTexture(SDL_GPUCopyPass* copy, SDL_GPUTexture* texture,
                         const TextureImage& image) {
        std::size_t start = 0;
        for (Uint32 level = 0; level < image.levels; ++level) {
            const Uint32 width = retricky::textures::levelSide(image.width, level);
            const Uint32 height = retricky::textures::levelSide(image.height, level);

            const std::size_t size = retricky::textures::compressedSize(width, height);
            if (image.compressed.size() - start < size) {
                return;
            }

            // The format stores blocks of 4 x 4 pixels in 16 bytes each.
            const Uint32 blocksAcross = (width + 3) / 4;
            uploadRows(copy, texture, image.compressed.data() + start,
                       {blocksAcross * 16, (height + 3) / 4, blocksAcross * 4},
                       {width, height, level});
            start += size;
            statistics_.textureBytes += size;
        }
    }

    SDL_GPUTexture* textureFor(SDL_GPUCopyPass* copy,
                               const std::shared_ptr<const TextureImage>& image,
                               std::uint64_t frameNumber) {
        if (!image || image->width == 0 || image->height == 0) {
            return white_;
        }

        if (image->meanwhile) {
            SDL_GPUTexture* texture = textureSentInParts(copy, image, frameNumber);
            return texture != nullptr ? texture : textureFor(copy, image->meanwhile, frameNumber);
        }

        auto found = textures_.find(image.get());
        if (found == textures_.end()) {
            const Clock::time_point start = Clock::now();
            const bool hd = !image->compressed.empty();
            SDL_GPUTexture* texture = makeTexture(
                image->width, image->height, SDL_GPU_TEXTUREUSAGE_SAMPLER,
                hd ? kHdTextureFormat : kPictureFormat, std::max<Uint32>(1, image->levels));
            if (texture == nullptr) {
                return white_;
            }

            ++statistics_.textureUploads;
            if (hd) {
                uploadHdTexture(copy, texture, *image);
            } else {
                image->waitUntilDecoded();
                uploadPixels(copy, texture, image->pixels.data(), image->width, image->height);
                statistics_.textureBytes += std::uint64_t{image->width} * image->height * 4;
            }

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
            statistics_.sendingTextures += millisecondsBetween(start, Clock::now());
        }

        found->second.lastUsedFrame = frameNumber;
        return found->second.texture;
    }

    // The texture of a picture that has something to show meanwhile, or null if
    // it is not all on the graphics card yet. These are large (up to 87 MB with
    // the mip levels), so each frame sends a part. Neither drawing them nor
    // sending them holds up the window.
    SDL_GPUTexture* textureSentInParts(SDL_GPUCopyPass* copy,
                                       const std::shared_ptr<const TextureImage>& image,
                                       std::uint64_t frameNumber) {
        if (!image->isDecoded()) {
            return nullptr;
        }

        const Clock::time_point start = Clock::now();
        auto found = textures_.find(image.get());
        if (found == textures_.end()) {
            SDL_GPUTexture* texture =
                makeTexture(image->width, image->height, SDL_GPU_TEXTUREUSAGE_SAMPLER,
                            kPictureFormat, image->levels);
            if (texture == nullptr) {
                return nullptr;
            }

            ++statistics_.textureUploads;
            found = textures_.emplace(image.get(), UploadedTexture{image, texture}).first;
        }

        UploadedTexture& sent = found->second;
        sent.lastUsedFrame = frameNumber;
        while (sent.nextLevel < image->levels) {
            const Uint32 width = std::max<Uint32>(1, image->width >> sent.nextLevel);
            const Uint32 height = std::max<Uint32>(1, image->height >> sent.nextLevel);
            const std::vector<std::uint32_t>& pixels =
                sent.nextLevel == 0 ? image->pixels : image->smallerLevels.at(sent.nextLevel - 1);
            const Uint32 room =
                kTextureUploadPart - std::min(kTextureUploadPart, textureUploadUsed_);

            const Uint32 rows = std::min(height - sent.nextRow, room / roundedUp(width * 4, 256));
            if (rows == 0) {
                break; // The rest in later frames.
            }

            uploadRows(copy, sent.texture, &pixels.at(std::size_t{sent.nextRow} * width),
                       {width * 4, rows, width}, {width, rows, sent.nextLevel, sent.nextRow});
            statistics_.textureBytes += std::uint64_t{width} * rows * 4;
            sent.nextRow += rows;
            if (sent.nextRow == height) {
                ++sent.nextLevel;
                sent.nextRow = 0;
            }
        }

        statistics_.sendingTextures += millisecondsBetween(start, Clock::now());
        return sent.nextLevel == image->levels ? sent.texture : nullptr;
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

    // The game picture is drawn as tall as it is shown in the window, times
    // the render scale, and as many times wider than the game's own picture
    // (640 x 480 at 4:3). A picture larger than it is shown is then shrunk to
    // that size, and a very large one is drawn in several parts (see
    // PicturePart).
    void makePictureFor(Uint32 windowWidth, Uint32 windowHeight) {
        const auto [shownWidth, shownHeight] = shownPictureSize(windowWidth, windowHeight);
        const bool canShrink = shrinkPipeline() != nullptr;
        const int asked = steadyFrameRateOn() ? steadyFrameRate_.scale() : renderScale();
        const int percent = canShrink ? asked : std::min(asked, 100);
        const Uint32 wantedHeight = shownHeight * static_cast<Uint32>(percent) / 100;
        constexpr auto kGamePictureHeight = static_cast<Uint32>(kGameHeight);
        float scale = static_cast<float>(std::max(wantedHeight, kGamePictureHeight)) /
                      static_cast<float>(kGameHeight);

        bool limited = false;
        const auto gameWidth = static_cast<float>(pictureWidth());
        if (gameWidth * scale > static_cast<float>(kLargestPicture)) {
            scale = static_cast<float>(kLargestPicture) / gameWidth;
            limited = true;
        }

        const auto width = static_cast<Uint32>(gameWidth * scale + 0.5f);
        const auto height = static_cast<Uint32>(static_cast<float>(kGameHeight) * scale + 0.5f);
        const std::uint64_t mostPixels = largePictureCheck_.mostPixels();
        const auto partCount =
            canShrink
                ? static_cast<Uint32>((std::uint64_t{width} * height + mostPixels - 1) / mostPixels)
                : Uint32{1};

        const std::pair shownSize{shownWidth, shownHeight};
        if (picture_ != nullptr && width == pictureWidthPixels_ && height == pictureHeightPixels_ &&
            shownSize == pictureShownAt_ && partCount == parts_.size()) {
            return;
        }

        SDL_ReleaseGPUTexture(device_, picture_);
        SDL_ReleaseGPUTexture(device_, wholePicture_);
        wholePicture_ = nullptr;
        SDL_ReleaseGPUTexture(device_, depth_);
        SDL_ReleaseGPUTexture(device_, visibility_);
        visibility_ = nullptr;   // Made again at the new size when needed.
        releaseShadowTextures(); // The same.
        releaseSmaaTextures();   // The same.
        pictureScale_ = scale;
        pictureWidthPixels_ = width;
        pictureHeightPixels_ = height;
        pictureShownAt_ = shownSize;
        divideIntoParts(partCount);
        reserveCardMemory();
        constexpr SDL_GPUTextureUsageFlags kDrawnAndRead =
            SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        picture_ = makeTexture(partWidth_, height, kDrawnAndRead);
        depth_ = makeTexture(partWidth_, height, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET,
                             depthFormat_);

        const bool putTogether = height > shownHeight || partCount > 1;
        if (putTogether) {
            wholePicture_ = makeTexture(shownWidth, shownHeight, kDrawnAndRead);
        }

        if (picture_ == nullptr || depth_ == nullptr || (putTogether && wholePicture_ == nullptr)) {
            SDL_ReleaseGPUTexture(device_, picture_);
            SDL_ReleaseGPUTexture(device_, depth_);
            picture_ = nullptr;
            depth_ = nullptr;
            return;
        }

        // The render scale drawn can differ from the one asked for: the
        // picture is never smaller than the game's own, nor wider than the
        // GPU allows.
        const Uint32 drawnPercent = height * 100 / shownHeight;
        retricky::core::logInfo(
            "window",
            "Drawing the game at " + std::to_string(width) + " x " + std::to_string(height) +
                (partCount > 1 ? " in " + std::to_string(partCount) + " parts" : "") + ", shown " +
                std::to_string(shownHeight) + " high in the window: render scale " +
                std::to_string(drawnPercent) + "% (asked for " + std::to_string(renderScale()) +
                "%" + (limited ? "; held back by what the graphics card can handle)" : ")"));
    }

    // ---- A large picture's parts ----
    //
    // A graphics card can become many times slower when what it draws into
    // is very large (see "Large pictures" in docs/graphics/3d-drawing.md). So
    // a very large picture is drawn as several upright strips, one after
    // another into the same smaller texture (picture_), and each is shrunk
    // into its place in wholePicture_ before the next is drawn.

    struct PicturePart {
        // Where the texture's left edge is in the picture, in its pixels.
        Uint32 left = 0;
        // The columns of wholePicture_ this part fills. The texture reaches a
        // little past them (see kPartMargin).
        Uint32 shownLeft = 0;
        Uint32 shownRight = 0;
    };

    // How far parts overlap, in the game's pixels: what is near a part's edge
    // must be in it for soft shadows, which blur across up to 10 of them.
    static constexpr float kPartMargin = 12;

    void divideIntoParts(Uint32 count) {
        parts_.assign(count, PicturePart{});
        partWidth_ = pictureWidthPixels_;
        const Uint32 shownWidth = pictureShownAt_.first;
        const auto margin = static_cast<Uint32>(std::ceil(kPartMargin * pictureScale_));
        if (count > 1) {
            partWidth_ = std::min(pictureWidthPixels_, pictureWidthPixels_ / count + 2 * margin);
        }
        for (Uint32 i = 0; i < count; ++i) {
            PicturePart& part = parts_[i];
            part.shownLeft = shownWidth * i / count;
            part.shownRight = shownWidth * (i + 1) / count;
            const Uint32 left = pictureColumn(part.shownLeft);
            part.left = std::min(left - std::min(left, margin), pictureWidthPixels_ - partWidth_);
        }
        part_ = parts_.front();
    }

    // The picture's column that is shown at a column of wholePicture_.
    Uint32 pictureColumn(Uint32 shownColumn) const {
        return static_cast<Uint32>(std::uint64_t{shownColumn} * pictureWidthPixels_ /
                                   pictureShownAt_.first);
    }

    // The pipeline that draws a part into wholePicture_, made the first time.
    // Null if it cannot be made.
    SDL_GPUGraphicsPipeline* shrinkPipeline() {
        if (shrinkPipeline_ == nullptr && !shrinkPipelineFailed_) {
            shrinkPipeline_ = fullScreenPipeline(windowPixelShader_);
            shrinkPipelineFailed_ = shrinkPipeline_ == nullptr;
        }
        return shrinkPipeline_;
    }

    // Copies the part just drawn to its place in wholePicture_, at the size it
    // is shown at. A picture is at most twice as wide and tall as that, so
    // each new pixel mixes about all the pixels it covers. The steps after
    // this one then have fewer to work on.
    void putPartInPlace(SDL_GPUCommandBuffer* commands) {
        SDL_GPUColorTargetInfo colour{};
        colour.texture = wholePicture_;
        colour.load_op = part_.shownLeft == 0 ? SDL_GPU_LOADOP_DONT_CARE : SDL_GPU_LOADOP_LOAD;
        colour.store_op = SDL_GPU_STOREOP_STORE;

        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &colour, 1, nullptr);
        if (pass == nullptr) {
            logGpuError("Could not put the picture together");
            return;
        }

        const auto [width, height] = pictureShownAt_;
        const float shrink = static_cast<float>(width) / static_cast<float>(pictureWidthPixels_);

        // The whole texture goes where it would be in the picture, and all but
        // the part's own columns is cut off.
        const SDL_GPUViewport viewport{static_cast<float>(part_.left) * shrink,
                                       0.0f,
                                       static_cast<float>(partWidth_) * shrink,
                                       static_cast<float>(height),
                                       0.0f,
                                       1.0f};
        const SDL_Rect own{static_cast<int>(part_.shownLeft), 0,
                           static_cast<int>(part_.shownRight - part_.shownLeft),
                           static_cast<int>(height)};
        SDL_SetGPUViewport(pass, &viewport);
        SDL_SetGPUScissor(pass, &own);
        SDL_BindGPUGraphicsPipeline(pass, shrinkPipeline());
        const SDL_GPUTextureSamplerBinding binding{picture_, pictureSampler_};
        SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
        pushGammaRamp(commands, nullptr);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
    }

    // Uploads the frame's new textures and all its vertices.
    void prepare(SDL_GPUCommandBuffer* commands, const Frame& frame, std::uint64_t frameNumber) {
        previousPictureWanted_ = false;
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        vertices_.clear();
        prepared_.clear();
        prepared_.reserve(frame.batches.size());
        frameData_.clear();
        frameInstructions_.clear();
        frameConstants_.clear();

        for (const Batch& batch : frame.batches) {
            PreparedBatch& prepared = prepared_.emplace_back();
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
            } else if (batch.kind == Batch::Kind::kProgram) {
                prepareTextures(copy, batch.settings, frameNumber, prepared);
                prepareProgramDraw(frame.programDraws[batch.programDraw], prepared);
                ++statistics_.programDraws;
            }

            prepared.vertexCount = static_cast<Uint32>(vertices_.size()) - prepared.firstVertex;
        }

        const std::span<const std::byte> vertexBytes = std::as_bytes(std::span(vertices_));
        statistics_.batches += frame.batches.size();
        statistics_.corners += vertices_.size() + frame.programDrawData.indices.size();
        if (!upload(copy, vertexBuffer_, SDL_GPU_BUFFERUSAGE_VERTEX, vertexBytes)) {
            vertices_.clear();
        }

        programDrawsReady_ =
            !frame.programDrawData.indices.empty() && sendProgramDraws(copy, frame);
        SDL_EndGPUCopyPass(copy);
        preparedWithPrevious_ = previousPicture_;
    }

    // Prepares the frame prepared last once more, after what is in it moved.
    // Its textures and triangles are the same, so only its vertices, their
    // values and the programs' constants are read again. Returns false if
    // that is not enough.
    bool prepareMoved(SDL_GPUCommandBuffer* commands, const Frame& frame) {
        if (!programDrawsReady_ || prepared_.size() != frame.batches.size() ||
            (previousPictureWanted_ && previousPicture_ != preparedWithPrevious_)) {
            return false;
        }

        for (std::size_t i = 0; i < prepared_.size(); ++i) {
            const Batch& batch = frame.batches[i];
            if (batch.kind == Batch::Kind::kProgram) {
                setAttributeValues(frame.programDraws[batch.programDraw], prepared_[i].program);
                ++statistics_.programDraws;
            }
        }

        for (const auto& [constants, start] : frameConstants_) {
            std::memcpy(&frameData_[start - kKeptVertexBytes], constants, sizeof(*constants));
        }

        statistics_.batches += frame.batches.size();
        statistics_.corners += vertices_.size() + frame.programDrawData.indices.size();
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        programDrawsReady_ = sendProgramDraws(copy, frame);
        SDL_EndGPUCopyPass(copy);
        return true;
    }

    static void setAttributeValues(const ProgramDraw& draw, ProgramUniforms& uniforms) {
        for (std::size_t i = 0; i < draw.attributes.size(); ++i) {
            std::ranges::copy(draw.attributes[i].value, uniforms.attributeValues[i]);
        }
    }

    // Uploads a draw's textures if they are new, and picks the samplers that
    // read them the way the game asked.
    void prepareTextures(SDL_GPUCopyPass* copy, const DrawSettings& settings,
                         std::uint64_t frameNumber, PreparedBatch& prepared) {
        for (int stage = 0; stage < kTextureStages; ++stage) {
            if (settings.textures[stage]) {
                prepared.textures[stage] = {textureFor(copy, settings.textures[stage], frameNumber),
                                            samplerFor(settings.sampling[stage])};
            } else if (settings.previousPicture[stage]) {
                // The game's front buffer: the picture last shown (black until
                // there is one).
                previousPictureWanted_ = true;
                prepared.textures[stage] = {previousPicture_ != nullptr ? previousPicture_ : black_,
                                            pictureSampler_};
            } else if (settings.pixelShader) {
                // A stage the game's pixel shader reads with no texture set
                // reads 0, as on the graphics chip. (Without a pixel shader,
                // a missing texture is white, so the draw is its colour.)
                prepared.textures[stage] = {black_, sampler_};
            }
        }
    }

    // Keeps a copy of this frame's picture for the next frame's draws that
    // read the front buffer, when this frame had any (they come in runs).
    void keepPictureForNextFrame(SDL_GPUCommandBuffer* commands) {
        if (!previousPictureWanted_) {
            return;
        }

        // After the picture changes size, the old one is read once more: it is
        // only made anew here.
        if (previousPicture_ == nullptr || previousPictureWidth_ != shown_.width ||
            previousPictureHeight_ != shown_.height) {
            SDL_ReleaseGPUTexture(device_, previousPicture_);
            previousPicture_ =
                makeTexture(shown_.width, shown_.height, SDL_GPU_TEXTUREUSAGE_SAMPLER);
            previousPictureWidth_ = shown_.width;
            previousPictureHeight_ = shown_.height;

            if (previousPicture_ == nullptr) {
                return;
            }
        }

        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        SDL_GPUTextureLocation source{};
        source.texture = shown_.texture;
        SDL_GPUTextureLocation destination{};
        destination.texture = previousPicture_;
        SDL_CopyGPUTextureToTexture(copy, &source, &destination, shown_.width, shown_.height, 1,
                                    false);
        SDL_EndGPUCopyPass(copy);
    }

    // A size rounded up to a multiple of 4 bytes: the shader reads the frame
    // data in whole words.
    static Uint32 wholeWords(std::size_t bytes) {
        return static_cast<Uint32>((bytes + 3) / 4 * 4);
    }

    // Adds bytes to the frame data and returns where they start in it.
    Uint32 addFrameData(const void* data, std::size_t bytes) {
        frameData_.resize(wholeWords(frameData_.size()));
        const Uint32 start = kKeptVertexBytes + static_cast<Uint32>(frameData_.size());
        const auto* first = static_cast<const std::byte*>(data);
        frameData_.insert(frameData_.end(), first, first + bytes);
        return start;
    }

    // Puts a draw's instructions and constants into the frame data (once per
    // frame, however many draws share them) and fills in its uniforms.
    void prepareProgramDraw(const ProgramDraw& draw, PreparedBatch& prepared) {
        if (!draw.instructions || !draw.constants || draw.instructions->empty()) {
            return;
        }
        ProgramUniforms& uniforms = prepared.program;
        uniforms.points = draw.points ? 1 : 0;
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

        setAttributeValues(draw, uniforms);
        for (int stage = 0; stage < kTextureStages; ++stage) {
            uniforms.textureScaleU[stage] = draw.textureScaleU[static_cast<std::size_t>(stage)];
            uniforms.textureScaleV[stage] = draw.textureScaleV[static_cast<std::size_t>(stage)];
        }

        prepared.indexCount = draw.indexCount;
    }

    // ---- What the program draws read ----
    //
    // The frame data buffer holds the vertices kept from picture to picture
    // (see vertex_store.h), then this picture's programs and constants
    // (frameData_), then its vertices that changed. The index buffer holds the
    // triangles kept, then those that changed.

    // Sends the graphics card what it does not have yet of the frame's program
    // draws, and fills in where each finds its vertices and triangles. Returns
    // false if it could not.
    bool sendProgramDraws(SDL_GPUCopyPass* copy, const Frame& frame) {
        frameData_.resize(wholeWords(frameData_.size()));

        const Uint32 changingStart = kKeptVertexBytes + static_cast<Uint32>(frameData_.size());
        while (true) {
            vertexStore_.startPicture(changingStart);
            for (std::size_t i = 0; i < prepared_.size(); ++i) {
                if (frame.batches[i].kind == Batch::Kind::kProgram) {
                    placeProgramDraw(frame.programDraws[frame.batches[i].programDraw],
                                     frame.programDrawData, prepared_[i]);
                }
            }

            const std::size_t vertexEnd = changingStart + vertexStore_.changingVertices().size();
            const std::size_t indexEnd = kKeptIndexBytes + vertexStore_.changingIndices().size();
            if (vertexEnd <= frameDataBuffer_.capacity && indexEnd <= indexBuffer_.capacity) {
                break;
            }

            // A new buffer is empty, so nothing is kept any more, and more is
            // to be sent. That may in turn need a larger buffer.
            vertexStore_.forget();
            if (!makeBuffer(frameDataBuffer_, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ,
                            kKeptVertexBytes, vertexEnd) ||
                !makeBuffer(indexBuffer_, SDL_GPU_BUFFERUSAGE_INDEX, kKeptIndexBytes, indexEnd)) {
                return false;
            }
        }

        std::vector<VertexStore::Piece> pieces = vertexStore_.newVertices();
        pieces.push_back({kKeptVertexBytes, frameData_});
        pieces.push_back({changingStart, vertexStore_.changingVertices()});
        std::vector<VertexStore::Piece> indexPieces = vertexStore_.newIndices();
        indexPieces.push_back({kKeptIndexBytes, vertexStore_.changingIndices()});
        return send(copy, frameDataBuffer_, pieces) && send(copy, indexBuffer_, indexPieces);
    }

    void placeProgramDraw(const ProgramDraw& draw, const ProgramDrawData& data,
                          PreparedBatch& prepared) {
        if (prepared.indexCount == 0) {
            return;
        }
        const VertexStore::Placed placed = vertexStore_.place(draw, data);
        prepared.firstIndex = placed.firstIndex;
        for (std::size_t i = 0; i < placed.attributes.size(); ++i) {
            const ProgramDraw::Attribute& attribute = placed.attributes[i];
            Uint32(&uniform)[4] = prepared.program.attributes[i];
            uniform[0] = attribute.offset;
            uniform[1] = attribute.stride;
            uniform[2] = attribute.type;
            uniform[3] = attribute.components;
        }
    }

    // Makes a buffer anew with room for `wanted` bytes and some more, unless
    // it has that already. kept: how much of it is for what is kept.
    bool makeBuffer(FrameBuffer& target, SDL_GPUBufferUsageFlags usage, Uint32 kept,
                    std::size_t wanted) {
        if (wanted <= target.capacity) {
            return true;
        }

        Uint32 changing = 1024 * 1024;
        while (kept + changing < wanted) {
            changing *= 2;
        }

        SDL_ReleaseGPUBuffer(device_, target.buffer);
        SDL_GPUBufferCreateInfo info{};
        info.usage = usage;
        info.size = kept + changing;
        target.buffer = SDL_CreateGPUBuffer(device_, &info);
        target.capacity = target.buffer != nullptr ? info.size : 0;

        if (target.buffer == nullptr) {
            logGpuError("Could not make room for the frame's drawing data");
        }

        return target.buffer != nullptr;
    }

    // Copies pieces of data to their places in a buffer. What the buffer holds
    // elsewhere stays. The graphics card does this after it has finished the
    // pictures before, so they are not disturbed.
    bool send(SDL_GPUCopyPass* copy, FrameBuffer& target,
              std::span<const VertexStore::Piece> pieces) {
        Uint32 bytes = 0;

        for (const VertexStore::Piece& piece : pieces) {
            bytes += static_cast<Uint32>(piece.bytes.size());
        }

        statistics_.dataBytes += bytes;
        if (bytes == 0) {
            return true;
        }

        std::byte* mapped = mapUpload(target, bytes);
        if (mapped == nullptr) {
            return false;
        }

        for (Uint32 at = 0; const VertexStore::Piece& piece : pieces) {
            std::ranges::copy(piece.bytes, mapped + at);
            at += static_cast<Uint32>(piece.bytes.size());
        }

        SDL_UnmapGPUTransferBuffer(device_, target.upload);
        for (Uint32 at = 0; const VertexStore::Piece& piece : pieces) {
            const auto size = static_cast<Uint32>(piece.bytes.size());
            if (size == 0) {
                continue;
            }

            const SDL_GPUTransferBufferLocation source{target.upload, at};
            const SDL_GPUBufferRegion destination{target.buffer, piece.start, size};
            SDL_UploadToGPUBuffer(copy, &source, &destination, false);
            at += size;
        }

        return true;
    }

    // Memory to write a buffer's new data into, at least `bytes` long. Null if
    // there is none.
    std::byte* mapUpload(FrameBuffer& target, Uint32 bytes) {
        if (bytes > target.uploadCapacity) {
            // Grow to the next power of two, so this rarely happens.
            Uint32 capacity = 64 * 1024;

            while (capacity < bytes) {
                capacity *= 2;
            }

            SDL_ReleaseGPUTransferBuffer(device_, target.upload);
            SDL_GPUTransferBufferCreateInfo info{};
            info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            info.size = capacity;
            target.upload = SDL_CreateGPUTransferBuffer(device_, &info);
            target.uploadCapacity = target.upload != nullptr ? capacity : 0;

            if (target.upload == nullptr) {
                logGpuError("Could not make room to send the frame's drawing data");
                return nullptr;
            }
        }

        // Cycling lets the GPU finish the last frame while this one is filled.
        return static_cast<std::byte*>(SDL_MapGPUTransferBuffer(device_, target.upload, true));
    }

    // Fills a buffer anew with a frame's worth of data, making it bigger first
    // if needed. Returns false if it could not.
    bool upload(SDL_GPUCopyPass* copy, FrameBuffer& target, SDL_GPUBufferUsageFlags usage,
                std::span<const std::byte> data) {
        if (data.empty()) {
            return true;
        }
        const VertexStore::Piece piece{0, data};
        return makeBuffer(target, usage, 0, data.size()) && send(copy, target, {&piece, 1});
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

        return beginPassWithDepth(commands, colour, clearDepth);
    }

    // Starts a pass that draws into the given target with the picture's depth
    // and stencil buffers.
    SDL_GPURenderPass* beginPassWithDepth(SDL_GPUCommandBuffer* commands,
                                          const SDL_GPUColorTargetInfo& colour, bool clearDepth) {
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
        startDrawingPart(pass);
        return pass;
    }

    // Makes a pass draw the current part of the picture, from the frame's
    // frame data and index buffers. The vertex buffer is bound before each
    // draw that reads it (see drawReadyMadeVertices).
    void startDrawingPart(SDL_GPURenderPass* pass) {
        if (pass == nullptr) {
            return;
        }

        // The whole picture, moved left so that this part is in the texture.
        const SDL_GPUViewport viewport{
            -static_cast<float>(part_.left),          0.0f, static_cast<float>(pictureWidthPixels_),
            static_cast<float>(pictureHeightPixels_), 0.0f, 1.0f};
        SDL_SetGPUViewport(pass, &viewport);

        if (programDrawsReady_) {
            SDL_BindGPUVertexStorageBuffers(pass, 0, &frameDataBuffer_.buffer, 1);
            SDL_GPUBufferBinding binding{indexBuffer_.buffer, 0};
            SDL_BindGPUIndexBuffer(pass, &binding, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        }
    }

    // The last batch drawn in a render pass, and what it was drawn with. Most
    // batches are much like the one before, and what stays the same need not
    // be worked out or handed to the graphics driver again.
    struct LastDrawn {
        const Batch* batch = nullptr; // Null: none yet in this pass.
        const PreparedBatch* prepared = nullptr;
        SDL_GPUGraphicsPipeline* pipeline = nullptr;
        bool ownShaders = false;
    };

    // True if the batch is drawn with the same pipeline as the last one.
    static bool samePipeline(const LastDrawn& last, const Batch& batch, const Frame& frame) {
        if (last.batch == nullptr || last.batch->kind != batch.kind ||
            last.batch->settings.pixelShader != batch.settings.pixelShader ||
            !(last.batch->settings.states == batch.settings.states)) {
            return false;
        }

        if (batch.kind != Batch::Kind::kProgram) {
            return true;
        }

        const ProgramDraw& a = frame.programDraws[last.batch->programDraw];
        const ProgramDraw& b = frame.programDraws[batch.programDraw];
        auto readTheSameWay = [](const ProgramDraw::Attribute& x, const ProgramDraw::Attribute& y) {
            return x.type == y.type && x.components == y.components;
        };

        return a.instructions == b.instructions &&
               std::equal(a.attributes.begin(), a.attributes.end(), b.attributes.begin(),
                          readTheSameWay);
    }

    static bool sameTextures(const PreparedBatch& a, const PreparedBatch& b) {
        auto same = [](const SDL_GPUTextureSamplerBinding& x,
                       const SDL_GPUTextureSamplerBinding& y) {
            return x.texture == y.texture && x.sampler == y.sampler;
        };
        return std::equal(std::begin(a.textures), std::end(a.textures), std::begin(b.textures),
                          same);
    }

    // The pipeline for a batch: with shaders written for the game's own if
    // they are ready, else with the general ones. Null if there is none.
    SDL_GPUGraphicsPipeline* pipelineForBatch(const Batch& batch, const Frame& frame,
                                              SDL_GPUTextureFormat target, bool& ownShaders) {
        const bool runsProgram = batch.kind == Batch::Kind::kProgram;
        const RenderStates& states = batch.settings.states;
        ownShaders = false;

        if (programShaders_) {
            // Both are asked for, so both get queued if they are new.
            SDL_GPUShader* vertexShader = programShaders_->screenVertexShader();
            if (runsProgram) {
                const ProgramDraw& draw = frame.programDraws[batch.programDraw];
                vertexShader = programShaders_->vertexShaderFor(draw.instructions, draw.attributes);
            }

            SDL_GPUShader* pixelShader =
                programShaders_->pixelShaderFor(batch.settings.pixelShader, states.alphaTest);
            if (vertexShader != nullptr && pixelShader != nullptr) {
                SDL_GPUGraphicsPipeline* pipeline =
                    ownShaderPipelineFor(states, runsProgram, vertexShader, pixelShader, target);
                if (pipeline != nullptr) {
                    ownShaders = true;
                    return pipeline;
                }
            }
        }

        return pipelineFor(states, runsProgram, target);
    }

    void drawBatches(SDL_GPUCommandBuffer* commands, const Frame& frame,
                     bool countVisibilityTests) {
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

        LastDrawn last; // Emptied whenever a new pass starts.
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

                last = {};
                continue;
            }

            const bool runsProgram = batch.kind == Batch::Kind::kProgram;
            if (runsProgram ? (prepared.indexCount == 0 || !programDrawsReady_)
                            : (prepared.vertexCount == 0 || vertices_.empty())) {
                continue;
            }

            if (countVisibilityTests && runsProgram && batch.settings.visibilityTest.active) {
                pass = countVisiblePixels(commands, pass, batch, prepared);
                if (pass == nullptr) {
                    return;
                }

                screenUniformsSet = false; // The count's draw set the program's.
                last = {};
            }

            const RenderStates& states = batch.settings.states;

            // A shadow layer to soften is drawn into the shadow mask instead
            // of the picture (see softenShadowLayer).
            const bool softened = softShadows() && isShadowLayer(states) && shadowStepsReady();
            if (softened) {
                SDL_EndGPURenderPass(pass);
                pass = beginShadowMaskPass(commands);

                if (pass == nullptr) {
                    return;
                }

                last = {};
            }

            const bool pipelineBound = samePipeline(last, batch, frame);
            LastDrawn now = last;
            if (!pipelineBound) {
                now.pipeline = pipelineForBatch(
                    batch, frame, softened ? kMaskFormat : kPictureFormat, now.ownShaders);
            }

            now.batch = &batch;
            now.prepared = &prepared;
            if (now.pipeline == nullptr) {
                if (softened) { // Back to the picture, without this layer.
                    SDL_EndGPURenderPass(pass);
                    pass = beginPicturePass(commands, nullptr, false);

                    if (pass == nullptr) {
                        return;
                    }
                }

                continue;
            }

            // Each batch counts once, however many parts there are.
            statistics_.ownShaderDraws += now.ownShaders && part_.shownLeft == 0 ? 1 : 0;
            if (last.batch == nullptr || !pipelineBound) {
                SDL_BindGPUGraphicsPipeline(pass, now.pipeline);
                if (states.stencilTest) {
                    SDL_SetGPUStencilReference(pass, static_cast<Uint8>(states.stencilReference));
                }

                if (states.blend) {
                    float constant[4];
                    colourToFloats(states.blendColour, constant);
                    SDL_SetGPUBlendConstants(
                        pass, SDL_FColor{constant[0], constant[1], constant[2], constant[3]});
                }
            }

            if (last.batch == nullptr || !sameTextures(*last.prepared, prepared)) {
                SDL_BindGPUFragmentSamplers(pass, 0, prepared.textures, kTextureStages);
            }

            if (last.batch == nullptr || !pipelineBound ||
                !(last.batch->settings.fog == batch.settings.fog)) {
                const CombinerUniforms combiners =
                    combinerUniforms(batch.settings.pixelShader.get(), states, batch.settings.fog);
                SDL_PushGPUFragmentUniformData(commands, 0, &combiners, sizeof(combiners));
            }

            last = now;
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

            if (softened) {
                SDL_EndGPURenderPass(pass);
                softenShadowLayer(commands);
                pass = beginPicturePass(commands, nullptr, false);
                if (pass == nullptr) {
                    return;
                }

                last = {};
            }
        }

        SDL_EndGPURenderPass(pass);
    }

    // The full-screen steps that soften shadows.
    enum ShadowStepKind { kShadowBlur, kShadowApply };
    struct ShadowStep {
        SDL_GPUShader* shader = nullptr;
        SDL_GPUGraphicsPipeline* pipeline = nullptr;
    };
    // As shadow_blur.frag.hlsl reads it.
    struct BlurUniforms {
        float step[2];
        float spread;
        std::int32_t reach;
    };

    // ---- Smooth edges (SMAA) ----
    //
    // SMAA (third_party/smaa, MIT licence) in its three steps over the
    // finished picture, at the size it is shown at: find the edges by
    // brightness (smaa_edges), work out how much to blend along them using
    // SMAA's two lookup textures (smaa_weights), and blend (smaa_blend) into
    // a second picture, which is then the one shown.

    enum SmaaStepKind { kSmaaEdges, kSmaaWeights, kSmaaBlend };
    struct SmaaStep {
        SDL_GPUShader* vertexShader = nullptr;
        SDL_GPUShader* pixelShader = nullptr;
        SDL_GPUGraphicsPipeline* pipeline = nullptr;
        SDL_GPUTextureFormat target = SDL_GPU_TEXTUREFORMAT_INVALID;
    };

    // Makes what SMAA needs the first time (and its picture-sized textures
    // after the picture changes size). False if it cannot be made: the
    // edges then stay as they are.
    bool smaaReady(SDL_GPUCommandBuffer* commands) {
        if (smaaFailed_) {
            return false;
        }

        auto fail = [this](const char* what) {
            smaaFailed_ = true;
            retricky::core::logError("window", std::string("Smooth edges are off: ") + what);
            return false;
        };

        for (SmaaStep& step : smaaSteps_) {
            if (step.pipeline == nullptr) {
                step.pipeline =
                    fullScreenPipeline(step.pixelShader, step.vertexShader, step.target);
            }

            if (step.pipeline == nullptr) {
                return fail("could not make its pipelines");
            }
        }

        if (smaaArea_ == nullptr) {
            // SMAA's lookup textures, in the formats SMAA gives them in.
            smaaArea_ = makeTexture(kSmaaAreaWidth, kSmaaAreaHeight, SDL_GPU_TEXTUREUSAGE_SAMPLER,
                                    SDL_GPU_TEXTUREFORMAT_R8G8_UNORM);
            smaaSearch_ = makeTexture(kSmaaSearchWidth, kSmaaSearchHeight,
                                      SDL_GPU_TEXTUREUSAGE_SAMPLER, SDL_GPU_TEXTUREFORMAT_R8_UNORM);
            if (smaaArea_ == nullptr || smaaSearch_ == nullptr) {
                return fail("could not make its lookup textures");
            }

            static_assert(sizeof(smaa_area_bin) == kSmaaAreaWidth * kSmaaAreaHeight * 2);
            static_assert(sizeof(smaa_search_bin) == kSmaaSearchWidth * kSmaaSearchHeight);
            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
            uploadPixels(copy, smaaArea_, smaa_area_bin, kSmaaAreaWidth, kSmaaAreaHeight, 0, 2);
            uploadPixels(copy, smaaSearch_, smaa_search_bin, kSmaaSearchWidth, kSmaaSearchHeight, 0,
                         1);
            SDL_EndGPUCopyPass(copy);
            retricky::core::logInfo("window", "Smooth edges (SMAA) are on");
        }

        if (smaaEdges_ == nullptr) {
            const SDL_GPUTextureUsageFlags usage =
                SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
            smaaEdges_ =
                makeTexture(shown_.width, shown_.height, usage, SDL_GPU_TEXTUREFORMAT_R8G8_UNORM);
            smaaWeights_ = makeTexture(shown_.width, shown_.height, usage);
            smaaOutput_ = makeTexture(shown_.width, shown_.height, usage);

            if (smaaEdges_ == nullptr || smaaWeights_ == nullptr || smaaOutput_ == nullptr) {
                releaseSmaaTextures();
                return fail("could not make its textures");
            }
        }

        return true;
    }

    void releaseSmaaTextures() {
        for (SDL_GPUTexture** texture : {&smaaEdges_, &smaaWeights_, &smaaOutput_}) {
            SDL_ReleaseGPUTexture(device_, *texture);
            *texture = nullptr;
        }
    }

    // Draws one SMAA step into a texture (cleared to nothing first, as SMAA
    // asks), reading the given textures.
    void drawSmaaStep(SDL_GPUCommandBuffer* commands, SmaaStepKind kind, SDL_GPUTexture* target,
                      std::initializer_list<SDL_GPUTexture*> sources) {
        SDL_GPUColorTargetInfo colour{};
        colour.texture = target;
        colour.load_op = SDL_GPU_LOADOP_CLEAR;
        colour.clear_color = SDL_FColor{0, 0, 0, 0};
        colour.store_op = SDL_GPU_STOREOP_STORE;

        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &colour, 1, nullptr);
        if (pass == nullptr) {
            logGpuError("Could not smooth the edges");
            return;
        }

        SDL_BindGPUGraphicsPipeline(pass, smaaSteps_[kind].pipeline);
        SDL_GPUTextureSamplerBinding bindings[3]{};
        Uint32 count = 0;
        for (SDL_GPUTexture* source : sources) {
            bindings[count++] = {source, pictureSampler_};
        }

        SDL_BindGPUFragmentSamplers(pass, 0, bindings, count);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
    }

    // Smooths the edges of the picture to show, and shows the result instead.
    void smoothShownPicture(SDL_GPUCommandBuffer* commands) {
        const auto width = static_cast<float>(shown_.width);
        const auto height = static_cast<float>(shown_.height);
        // As the SMAA shaders read it (SMAA_RT_METRICS).
        const float metrics[4] = {1.0f / width, 1.0f / height, width, height};
        SDL_PushGPUVertexUniformData(commands, 0, metrics, sizeof(metrics));
        SDL_PushGPUFragmentUniformData(commands, 0, metrics, sizeof(metrics));
        drawSmaaStep(commands, kSmaaEdges, smaaEdges_, {shown_.texture});
        drawSmaaStep(commands, kSmaaWeights, smaaWeights_, {smaaEdges_, smaaArea_, smaaSearch_});
        drawSmaaStep(commands, kSmaaBlend, smaaOutput_, {shown_.texture, smaaWeights_});
        shown_.texture = smaaOutput_;
    }

    // ---- Soft shadows ----
    //
    // The game draws shadows with the stencil buffer: the shapes of the
    // shadows mark it, then one full-screen layer multiplies the picture by
    // its alpha where it is marked, which gives hard edges. To soften them,
    // the layer is drawn into a picture of its own instead, the shadow mask:
    // one number a pixel, the factor to darken it by (1 where there is no
    // shadow). The mask is blurred at the game's own resolution, and the
    // picture is multiplied by that. Only shadows are drawn at the picture's
    // full size, so this stays cheap however large the picture is.

    // A full-screen layer that darkens where the stencil allows: it blends
    // as picture * source alpha (OpenGL's GL_ZERO and GL_SRC_ALPHA).
    bool isShadowLayer(const RenderStates& states) const {
        constexpr std::uint32_t kZero = 0;
        constexpr std::uint32_t kSourceAlpha = 0x302;
        const bool layer = hasStencil_ && states.stencilTest && states.blend &&
                           states.blendSource == kZero && states.blendDestination == kSourceAlpha;
        if (layer && !shadowLayerLogged_) {
            shadowLayerLogged_ = true;
            retricky::core::logInfo("window", "Shadow layer found: shadows are softened");
        }
        return layer;
    }

    Uint32 partWidthInGamePixels() const {
        return static_cast<Uint32>(
            std::lround(static_cast<float>(partWidth_) / static_cast<float>(pictureScale_)));
    }

    // Makes the pipelines and textures soft shadows need, the first time.
    // False if they cannot be made (shadows then stay hard).
    bool shadowStepsReady() {
        if (shadowStepsFailed_) {
            return false;
        }

        for (ShadowStep& step : shadowSteps_) {
            if (step.pipeline == nullptr && step.shader != nullptr) {
                step.pipeline = &step == &shadowSteps_[kShadowApply]
                                    ? fullScreenPipeline(step.shader, nullptr, kPictureFormat, true)
                                    : fullScreenPipeline(step.shader, nullptr, kMaskFormat);
            }

            if (step.pipeline == nullptr) {
                shadowStepsFailed_ = true;
                retricky::core::logError("window", "Soft shadows could not be set up");
                return false;
            }
        }

        if (shadowMask_ == nullptr) {
            const SDL_GPUTextureUsageFlags usage =
                SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
            shadowMask_ = makeTexture(partWidth_, pictureHeightPixels_, usage, kMaskFormat);
            for (SDL_GPUTexture*& factors : shadowFactors_) {
                factors = makeTexture(partWidthInGamePixels(), kGameHeight, usage, kMaskFormat);
            }

            if (shadowMask_ == nullptr || shadowFactors_[0] == nullptr ||
                shadowFactors_[1] == nullptr) {
                releaseShadowTextures();
                shadowStepsFailed_ = true;
                return false;
            }
        }

        return true;
    }

    void releaseShadowTextures() {
        SDL_ReleaseGPUTexture(device_, shadowMask_);
        shadowMask_ = nullptr;
        for (SDL_GPUTexture*& factors : shadowFactors_) {
            SDL_ReleaseGPUTexture(device_, factors);
            factors = nullptr;
        }
    }

    // A pipeline that draws one full-screen triangle (window.vert.hlsl unless
    // another vertex shader is given) with the given pixel shader into a
    // texture of the given format, without depth. darkens: the texture's
    // colours are multiplied by the shader's alpha.
    SDL_GPUGraphicsPipeline* fullScreenPipeline(SDL_GPUShader* pixelShader,
                                                SDL_GPUShader* vertexShader = nullptr,
                                                SDL_GPUTextureFormat format = kPictureFormat,
                                                bool darkens = false) {
        if (vertexShader == nullptr) {
            vertexShader = windowVertexShader_;
        }

        if (vertexShader == nullptr || pixelShader == nullptr) {
            return nullptr;
        }

        SDL_GPUColorTargetDescription target{};
        target.format = format;
        if (darkens) {
            target.blend_state.enable_blend = true;
            target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
            target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
            target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
            target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
            target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        }

        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = vertexShader;
        info.fragment_shader = pixelShader;
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        info.target_info.color_target_descriptions = &target;
        info.target_info.num_color_targets = 1;

        SDL_GPUGraphicsPipeline* pipeline = SDL_CreateGPUGraphicsPipeline(device_, &info);
        if (pipeline == nullptr) {
            logGpuError("Could not make a full-screen pipeline");
        }

        return pipeline;
    }

    // Starts drawing into the shadow mask, with the picture's depth and
    // stencil. Everything is without shadow (1) to begin with.
    SDL_GPURenderPass* beginShadowMaskPass(SDL_GPUCommandBuffer* commands) {
        SDL_GPUColorTargetInfo mask{};
        mask.texture = shadowMask_;
        mask.load_op = SDL_GPU_LOADOP_CLEAR;
        mask.clear_color = SDL_FColor{1.0f, 1.0f, 1.0f, 1.0f};
        mask.store_op = SDL_GPU_STOREOP_STORE;
        return beginPassWithDepth(commands, mask, false);
    }

    // Draws one full-screen step into a texture, reading another. keepTarget:
    // the step changes what is in the target already.
    void drawShadowStep(SDL_GPUCommandBuffer* commands, ShadowStepKind kind, SDL_GPUTexture* source,
                        SDL_GPUTexture* target, bool keepTarget = false) {
        SDL_GPUColorTargetInfo colour{};
        colour.texture = target;
        colour.load_op = keepTarget ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_DONT_CARE;
        colour.store_op = SDL_GPU_STOREOP_STORE;

        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &colour, 1, nullptr);
        if (pass == nullptr) {
            logGpuError("Could not soften the shadows");
            return;
        }

        SDL_BindGPUGraphicsPipeline(pass, shadowSteps_[kind].pipeline);
        const SDL_GPUTextureSamplerBinding binding{source, pictureSampler_};
        SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
    }

    // After the shadow layer: the mask, blurred across and down, darkens the
    // picture.
    void softenShadowLayer(SDL_GPUCommandBuffer* commands) {
        // The curve's width in game pixels: 0.75 to 4 for softness 0 to 100.
        const float spread = 0.75f + 3.25f * static_cast<float>(shadowSoftness()) / 100.0f;
        BlurUniforms blur{};
        blur.spread = spread;
        blur.reach = static_cast<std::int32_t>(std::ceil(2.5f * spread));
        blur.step[0] = 1.0f / static_cast<float>(partWidthInGamePixels());
        SDL_PushGPUFragmentUniformData(commands, 0, &blur, sizeof(blur));
        drawShadowStep(commands, kShadowBlur, shadowMask_, shadowFactors_[0]);
        blur.step[0] = 0.0f;
        blur.step[1] = 1.0f / static_cast<float>(kGameHeight);
        SDL_PushGPUFragmentUniformData(commands, 0, &blur, sizeof(blur));
        drawShadowStep(commands, kShadowBlur, shadowFactors_[0], shadowFactors_[1]);

        drawShadowStep(commands, kShadowApply, shadowFactors_[1], picture_, true);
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
        SharedFence fence; // Signalled when the GPU has finished.
        std::vector<VisibilityDownload> downloads;
    };

    SDL_GPUGraphicsPipeline* visibilityPipelineFor(const RenderStates& states) {
        const RenderStates key = pipelineKey(states);
        auto found = visibilityPipelines_.find(key);
        if (found != visibilityPipelines_.end()) {
            return found->second;
        }
        // Kept even if null, so that it is not tried again.
        SDL_GPUGraphicsPipeline* pipeline =
            makePipeline(key, true, kPictureFormat, nullptr, nullptr, true);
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
        SDL_GPUGraphicsPipeline* pipeline =
            visibilityShader_ != nullptr ? visibilityPipelineFor(batch.settings.states) : nullptr;
        const Uint32 width = pictureWidthPixels_;

        const Uint32 height = pictureHeightPixels_;
        if (visibility_ == nullptr) {
            visibility_ = makeTexture(partWidth_, height, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
        }

        if (pipeline == nullptr || visibility_ == nullptr) {
            if (part_.shownLeft == 0) { // Can't count: as if nothing is in front.
                reportVisibilityTestPixels(test.number,
                                           static_cast<std::uint64_t>(test.right - test.left) *
                                               static_cast<std::uint64_t>(test.bottom - test.top));
            }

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

        Uint32 left = toPicture(std::floor(stretched(test.left)), width);
        const Uint32 top = toPicture(std::floor(test.top), height);
        Uint32 right = toPicture(std::ceil(stretched(test.right)), width);
        const Uint32 bottom = toPicture(std::ceil(test.bottom), height);
        if (right <= left || bottom <= top) {
            reportVisibilityTestPixels(test.number, 0); // Off the screen.
            return pass;
        }

        // Parts overlap, so each counts only its own columns.
        left = std::max(left, pictureColumn(part_.shownLeft));
        right = std::min(right, pictureColumn(part_.shownRight));
        if (right <= left) {
            return pass; // In another part.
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
            startDrawingPart(testPass);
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
            source.x = left - part_.left;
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
            if (SDL_QueryGPUFence(device_, pending->fence.get())) {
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

        SDL_GPUGraphicsPipeline* pipeline = gammaRamp != nullptr ? windowPipeline() : nullptr;
        if (pipeline == nullptr) {
            SDL_GPUBlitInfo blit{};
            blit.source.texture = shown_.texture;
            blit.source.w = shown_.width;
            blit.source.h = shown_.height;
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
        const SDL_GPUTextureSamplerBinding binding{shown_.texture, pictureSampler_};
        SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
        pushGammaRamp(commands, gammaRamp);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
    }

    // Hands window.frag.hlsl the ramp as it reads it: red, green and blue from
    // 0 to 1 for each brightness. Null: every brightness stays as it is.
    static void pushGammaRamp(SDL_GPUCommandBuffer* commands, const GammaRamp* gammaRamp) {
        constexpr std::size_t kColours = 3;
        constexpr std::size_t kBrightnesses = 256;
        float ramp[kBrightnesses][4];
        for (std::size_t brightness = 0; brightness < kBrightnesses; ++brightness) {
            for (std::size_t colour = 0; colour < kColours; ++colour) {
                const std::size_t shown = gammaRamp != nullptr
                                              ? (*gammaRamp)[colour * kBrightnesses + brightness]
                                              : brightness;
                ramp[brightness][colour] = static_cast<float>(shown) / 255.0f;
            }
            ramp[brightness][3] = 1.0f;
        }
        SDL_PushGPUFragmentUniformData(commands, 0, ramp, sizeof(ramp));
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

    // Puts the settings menu, if it is open, over the window's top left corner.
    void copyMenuToWindow(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* window,
                          Uint32 windowWidth, Uint32 windowHeight) {
        if (menu_ == nullptr) {
            return;
        }

        const auto width = static_cast<Uint32>(menu_->w);
        const auto height = static_cast<Uint32>(menu_->h);
        if (menuTexture_ == nullptr || width != menuWidth_ || height != menuHeight_) {
            SDL_ReleaseGPUTexture(device_, menuTexture_);
            menuTexture_ = makeTexture(
                width, height, SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
            menuWidth_ = width;
            menuHeight_ = height;
            menuChanged_ = true;
        }

        if (menuTexture_ == nullptr) {
            return;
        }

        if (menuChanged_) {
            // One row after another: a surface's rows can be further apart.
            std::vector<std::uint32_t> pixels(static_cast<std::size_t>(width) * height);
            for (std::size_t row = 0; row < height; ++row) {
                std::memcpy(&pixels[row * width],
                            static_cast<const std::byte*>(menu_->pixels) +
                                row * static_cast<std::size_t>(menu_->pitch),
                            static_cast<std::size_t>(width) * 4);
            }

            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
            uploadPixels(copy, menuTexture_, pixels.data(), width, height);
            SDL_EndGPUCopyPass(copy);
            menuChanged_ = false;
        }

        SDL_GPUBlitInfo blit{};
        blit.source.texture = menuTexture_;
        blit.source.w = std::min(width, windowWidth);
        blit.source.h = std::min(height, windowHeight);
        blit.destination.texture = window;
        blit.destination.w = blit.source.w;
        blit.destination.h = blit.source.h;
        blit.load_op = SDL_GPU_LOADOP_LOAD;
        blit.filter = SDL_GPU_FILTER_NEAREST;
        SDL_BlitGPUTexture(commands, &blit);
    }

    // Saves the picture as a PNG file, as large as it is shown and through the
    // gamma ramp, but without the settings menu and the window's black bars.
    void submitAndSaveScreenshot(SDL_GPUCommandBuffer* commands, const char* fileName,
                                 const GammaRamp* gammaRamp, std::pair<Uint32, Uint32> size) {
        const auto [width, height] = size;
        const SDL_GPUTextureFormat format = SDL_GetGPUSwapchainTextureFormat(device_, window_);

        // The last byte of a pixel is left out: it means nothing here.
        const SDL_PixelFormat pixelFormat = format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM
                                                ? SDL_PIXELFORMAT_BGRX32
                                                : SDL_PIXELFORMAT_RGBX32;
        SDL_GPUTexture* shown =
            width > 0 ? makeTexture(width, height, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, format)
                      : nullptr;
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        info.size = width * height * 4;
        SDL_GPUTransferBuffer* transfer =
            shown != nullptr ? SDL_CreateGPUTransferBuffer(device_, &info) : nullptr;
        if (transfer == nullptr) {
            logGpuError("Could not save a screenshot");
            SDL_ReleaseGPUTexture(device_, shown);
            SDL_SubmitGPUCommandBuffer(commands);
            return;
        }

        copyPictureToWindow(commands, shown, width, height, gammaRamp);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        SDL_GPUTextureRegion source{};
        source.texture = shown;
        source.w = width;
        source.h = height;
        source.d = 1;
        SDL_GPUTextureTransferInfo destination{};
        destination.transfer_buffer = transfer;
        SDL_DownloadFromGPUTexture(copy, &source, &destination);
        SDL_EndGPUCopyPass(copy);

        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
        bool saved = false;
        if (fence != nullptr) {
            SDL_WaitForGPUFences(device_, true, &fence, 1);
            SDL_ReleaseGPUFence(device_, fence);

            if (void* pixels = SDL_MapGPUTransferBuffer(device_, transfer, false)) {
                SDL_Surface* surface =
                    SDL_CreateSurfaceFrom(static_cast<int>(width), static_cast<int>(height),
                                          pixelFormat, pixels, static_cast<int>(width * 4));
                saved = surface != nullptr && SDL_SavePNG(surface, fileName);
                SDL_DestroySurface(surface);
                SDL_UnmapGPUTransferBuffer(device_, transfer);
            }
        }

        if (saved) {
            retricky::core::logInfo("window", std::string("Saved the screenshot ") + fileName);
        } else {
            logGpuError("Could not save a screenshot");
        }

        SDL_ReleaseGPUTransferBuffer(device_, transfer);
        SDL_ReleaseGPUTexture(device_, shown);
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
            "%.1f, preparing %.1f, recording %.1f, submitting %.1f; the graphics card worked "
            "%.1f). Per frame: %.0f batches "
            "(%.0f with shaders of their own), %.0f program draws, %.0f corners, %.0f KB of data, "
            "%.1f texture uploads (%.0f KB); %zu textures on the GPU. Slowest frame %.0f ms; "
            "%llu new pipelines took %.0f ms in all",
            frames / seconds, s.waitingForScreen / frames, s.preparing / frames,
            s.recording / frames, s.submitting / frames, s.cardWorking / frames,
            static_cast<double>(s.batches) / frames, static_cast<double>(s.ownShaderDraws) / frames,
            static_cast<double>(s.programDraws) / frames, static_cast<double>(s.corners) / frames,
            static_cast<double>(s.dataBytes) / frames / 1024.0,
            static_cast<double>(s.textureUploads) / frames,
            static_cast<double>(s.textureBytes) / frames / 1024.0, textures_.size(), s.slowestFrame,
            static_cast<unsigned long long>(s.newPipelines), s.makingPipelines);
        retricky::core::logInfo("window", text);

        if (cardMemory_) {
            retricky::core::logInfo("window", cardMemory_->describe());
        }

        s = WindowStatistics{};
    }

    // Asks for room on the card for what is drawn into and the textures of
    // one course, before the pictures are made at a new size.
    void reserveCardMemory() {
        if (!cardMemory_) {
            return;
        }

        // What is drawn into: colours (4 bytes a pixel), depth and stencil (up
        // to 8) and the shadow mask (1).
        constexpr std::uint64_t kBytesDrawn = 4 + 8 + 1;

        // At the size shown: the picture put together (4), the one before it (4)
        // and what SMAA draws into (edges 2, weights 4 and result 4).
        constexpr std::uint64_t kBytesShown = 4 + 4 + 10;
        constexpr std::uint64_t kForTheRest = 256 * 1024 * 1024;
        const std::uint64_t wanted =
            std::uint64_t{partWidth_} * pictureHeightPixels_ * kBytesDrawn +
            std::uint64_t{pictureShownAt_.first} * pictureShownAt_.second * kBytesShown +
            kForTheRest;

        const std::uint64_t reserved = cardMemory_->reserve(wanted);
        if (reserved < wanted) {
            retricky::core::logWarning("window", "The graphics card's memory is nearly full: " +
                                                     std::to_string(reserved / (1024 * 1024)) +
                                                     " of " +
                                                     std::to_string(wanted / (1024 * 1024)) +
                                                     " MB could be reserved for the game");
        }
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
    static constexpr SDL_GPUTextureFormat kHdTextureFormat = SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM;
    static constexpr SDL_GPUTextureFormat kMaskFormat = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
    // The widest picture drawn: the largest texture Direct3D 12 and most
    // Vulkan GPUs can make.
    static constexpr Uint32 kLargestPicture = 16384;

    SDL_GPUDevice* device_;
    SDL_Window* window_;
    std::unique_ptr<CardMemory> cardMemory_; // Null where there are no numbers about it.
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

    // The same two for drawing into the shadow mask.
    std::map<RenderStates, SDL_GPUGraphicsPipeline*, PipelineKeyLess> maskPipelines_;
    std::map<RenderStates, SDL_GPUGraphicsPipeline*, PipelineKeyLess> programMaskPipelines_;

    // The vertex programs' own shaders, if this PC can compile them.
    std::unique_ptr<ProgramShaderCache> programShaders_;
    std::map<OwnShaderPipelineKey, SDL_GPUGraphicsPipeline*, OwnShaderPipelineKeyLess>
        ownShaderPipelines_;
    int newOwnShaderPipelines_ = 0;            // Made this frame.
    SDL_GPUSampler* sampler_ = nullptr;        // Untextured draws: anything will do.
    SDL_GPUSampler* pictureSampler_ = nullptr; // Full-screen pictures: clamp.

    // Game textures, by the way the game reads them (see samplerFor).
    std::map<SamplerKey, SDL_GPUSampler*> samplers_;
    SamplerKey lastSamplerKey_; // The one asked for last, and its key.
    SDL_GPUSampler* lastSampler_ = nullptr;

    // Showing the game picture in the window through the game's gamma ramp
    // (window.vert.hlsl and window.frag.hlsl). Without them the picture is
    // copied as it is.
    SDL_GPUShader* windowVertexShader_ = nullptr;
    SDL_GPUShader* windowPixelShader_ = nullptr;
    SDL_GPUGraphicsPipeline* windowPipeline_ = nullptr;
    SDL_GPUTextureFormat windowFormat_ = SDL_GPU_TEXTUREFORMAT_INVALID;

    // Smooth edges (see smaaReady).
    SmaaStep smaaSteps_[3];
    SDL_GPUTexture* smaaArea_ = nullptr; // SMAA's lookup textures.
    SDL_GPUTexture* smaaSearch_ = nullptr;
    SDL_GPUTexture* smaaEdges_ = nullptr; // Picture-sized, made again with the picture.
    SDL_GPUTexture* smaaWeights_ = nullptr;
    SDL_GPUTexture* smaaOutput_ = nullptr;
    bool smaaFailed_ = false;
    static constexpr Uint32 kSmaaAreaWidth = 160;
    static constexpr Uint32 kSmaaAreaHeight = 560;
    static constexpr Uint32 kSmaaSearchWidth = 64;
    static constexpr Uint32 kSmaaSearchHeight = 16;

    // Soft shadows (see isShadowLayer).
    ShadowStep shadowSteps_[2];
    SDL_GPUTexture* shadowMask_ = nullptr; // The factor a shadow layer darkens each pixel by.
    SDL_GPUTexture* shadowFactors_[2] = {nullptr, nullptr}; // At the game's resolution.
    bool shadowStepsFailed_ = false;
    mutable bool shadowLayerLogged_ = false;

    // What the game is drawn into: its picture, or one part of it at a time.
    SDL_GPUTexture* picture_ = nullptr;
    std::vector<PicturePart> parts_; // At least one once there is a picture.
    PicturePart part_;               // The one being drawn.
    Uint32 partWidth_ = 0;           // picture_'s width in pixels. Its height is the picture's.

    // The picture at the size it is shown, if it is drawn larger or in parts.
    SDL_GPUTexture* wholePicture_ = nullptr;
    SDL_GPUGraphicsPipeline* shrinkPipeline_ = nullptr;
    bool shrinkPipelineFailed_ = false;

    // What the window shows: one of these two, or that with smooth edges.
    struct Shown {
        SDL_GPUTexture* texture = nullptr;
        Uint32 width = 0;
        Uint32 height = 0;
    };

    Shown shown_;
    SDL_GPUTexture* depth_ = nullptr;      // Its depth buffer.
    SDL_GPUTexture* visibility_ = nullptr; // Visibility test draws mark their pixels here.

    // Picture pixels per game pixel, and the whole picture's size in pixels.
    float pictureScale_ = 0;
    Uint32 pictureWidthPixels_ = 0;
    Uint32 pictureHeightPixels_ = 0;
    std::pair<Uint32, Uint32> pictureShownAt_; // Its size in the window.
    LargePictureCheck largePictureCheck_;
    std::vector<VisibilityDownload> recordedDownloads_; // In this frame's commands.
    std::vector<PendingDownloads> pendingDownloads_;    // Waiting for the GPU.
    std::unique_ptr<GpuTimer> gpuTimer_ = std::make_unique<GpuTimer>(device_);
    SteadyFrameRate steadyFrameRate_{renderScale()};

    // How finished pictures reach the screen, and the settings that was
    // chosen for: vertical sync, and whether pictures in between are shown.
    const char* presentModeName_ = "vsync";
    std::pair<bool, bool> presentModeIsFor_;

    // The settings menu (see showMenu), and its copy on the graphics card.
    const SDL_Surface* menu_ = nullptr;
    int menuNumber_ = 0;
    bool menuChanged_ = false;
    SDL_GPUTexture* menuTexture_ = nullptr;
    Uint32 menuWidth_ = 0;
    Uint32 menuHeight_ = 0;
    Clock::time_point lastPictureShown_ = Clock::now();

    SDL_GPUTexture* white_ = nullptr; // Used by untextured draws.
    SDL_GPUTexture* black_ = nullptr; // Read by pixel shaders from stages with no texture.
    // The last frame's picture, for draws that read the front buffer, and
    // whether this frame had any.
    SDL_GPUTexture* previousPicture_ = nullptr;
    Uint32 previousPictureWidth_ = 0;
    Uint32 previousPictureHeight_ = 0;
    bool previousPictureWanted_ = false;
    SDL_GPUTexture* preparedWithPrevious_ = nullptr; // previousPicture_ at the last prepare.
    std::unordered_map<const TextureImage*, UploadedTexture> textures_;
    SDL_GPUTexture* fullScreen_ = nullptr;
    Uint32 fullScreenWidth_ = 0;
    Uint32 fullScreenHeight_ = 0;
    std::shared_ptr<const TextureImage> fullScreenImage_;
    WindowStatistics statistics_;
    PictureTimes lastTimes_;

    // The frame's drawing data, gathered by prepare() and uploaded each frame.
    std::vector<PreparedBatch> prepared_;
    std::vector<GpuVertex> vertices_; // Ready-made vertices.
    FrameBuffer vertexBuffer_;
    std::vector<std::byte> frameData_; // Programs and constants.
    // What the program draws read (see sendProgramDraws).
    static constexpr Uint32 kKeptVertexBytes = 32 * 1024 * 1024;
    static constexpr Uint32 kKeptIndexBytes = 8 * 1024 * 1024;
    VertexStore vertexStore_{kKeptVertexBytes, kKeptIndexBytes};
    // Where textures are put on their way to the graphics card, and how much of
    // it this picture has used. Enough for what is new in most pictures.
    static constexpr Uint32 kTextureUploadRoom = 8 * 1024 * 1024;
    // Once this much is used, the pictures that are sent in parts wait for the
    // next frame.
    static constexpr Uint32 kTextureUploadPart = kTextureUploadRoom / 2;
    SDL_GPUTransferBuffer* textureUpload_ = nullptr;
    Uint32 textureUploadUsed_ = 0;

    FrameBuffer frameDataBuffer_;
    FrameBuffer indexBuffer_;
    bool programDrawsReady_ = false; // This frame's are uploaded.
    // Where each program's instructions and each set of constants are in
    // the frame data.
    std::map<const void*, Uint32> frameInstructions_;
    std::map<const std::array<float, 192 * 4>*, Uint32> frameConstants_;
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
