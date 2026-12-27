// Draws a piece of ground that reaches from far ahead to exactly level with the
// camera, with the shader ReTricky writes for a vertex program of the game. The
// corner there has a distance of 0. Graphics cards drew it in the middle of the
// screen, as a long wedge; see "Corners level with the camera" in
// docs/graphics/3d-drawing.md. Passes without a graphics card.

#include "program_shader.h"

#include "simple_test.h"

#include <SDL3/SDL.h>
#include <d3dcompiler.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

namespace {

// The game's screen; the picture has a pixel for each of its own.
constexpr Uint32 kWidth = 640;
constexpr Uint32 kHeight = 480;
constexpr SDL_GPUTextureFormat kFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
constexpr std::uint32_t kFloatNumbers = 2; // Direct3D's number for this type.

// The end of the game's own programs: the position and 1 / w, then the position
// multiplied by that.
//   mov oPos, v0      with   rcc r1, v0.w
//   mul oPos.xyz, v0, r1
const std::vector<std::uint32_t> kDivideByDistance = {
    0,
    (3u << 25) | (1u << 21) | 0x1Bu,
    2u << 26 | 0xFFu << 2,
    (2u << 28) | (0xFu << 16) | (0xFu << 12) | (1u << 11),
    0,
    (2u << 21) | 0x1Bu,
    (2u << 26) | (0x1Bu << 17) | (1u << 13) | (1u << 11),
    (0xEu << 12) | (1u << 11) | 1u,
};

// What the shader reads for a draw; see Draw in program.vert.hlsl.
struct Uniforms {
    std::uint32_t programStart = 0;
    std::uint32_t instructionCount = 0;
    std::uint32_t constantsStart = 0;
    std::uint32_t drawsPoints = 0;
    std::array<float, 4> screen = {kWidth, kHeight, 0, 1};
    std::array<float, 4> textureScaleU = {1, 1, 1, 1};
    std::array<float, 4> textureScaleV = {1, 1, 1, 1};
    std::array<std::array<std::uint32_t, 4>, 16> attributes = {};
    std::array<std::array<float, 4>, 16> attributeValues = {};
};

using Corner = std::array<float, 4>;

// A corner of the ground, which lies below the camera: how far to the right it
// is, and how far ahead. The game's programs turn a place into numbers like
// these before they divide by the last one.
Corner groundCorner(float right, float ahead) {
    constexpr float kNear = 25.0f; // The game draws nothing nearer than this.
    constexpr float kBelow = 100.0f;
    constexpr float kMiddleX = kWidth / 2.0f;
    constexpr float kMiddleY = kHeight / 2.0f;
    constexpr float kSize = 300.0f;
    return {right * kSize + kMiddleX * ahead, kBelow * kSize + kMiddleY * ahead, ahead - kNear,
            ahead};
}

SDL_GPUShader* makeShader(SDL_GPUDevice* device, const std::string& source, bool vertex) {
    ID3DBlob* code = nullptr;
    ID3DBlob* errors = nullptr;
    if (FAILED(D3DCompile(source.data(), source.size(), nullptr, nullptr, nullptr, "main",
                          vertex ? "vs_5_1" : "ps_5_1", D3DCOMPILE_OPTIMIZATION_LEVEL1, 0, &code,
                          &errors))) {
        std::printf("%s\n", errors != nullptr ? static_cast<char*>(errors->GetBufferPointer())
                                              : "The shader was not compiled");
        return nullptr;
    }

    SDL_GPUShaderCreateInfo info{};
    info.code = static_cast<const Uint8*>(code->GetBufferPointer());
    info.code_size = code->GetBufferSize();
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_DXBC;
    info.stage = vertex ? SDL_GPU_SHADERSTAGE_VERTEX : SDL_GPU_SHADERSTAGE_FRAGMENT;
    info.num_storage_buffers = vertex ? 1 : 0;
    info.num_uniform_buffers = vertex ? 1 : 0;
    SDL_GPUShader* shader = SDL_CreateGPUShader(device, &info);
    code->Release();
    return shader;
}

// Draws white triangles on black, and reads their pictures back.
class Drawer {
  public:
    explicit Drawer(SDL_GPUDevice* device) : device_(device) {
        SDL_GPUShader* vertexShader =
            makeShader(device, vertex_program::hlslShaderFor(kDivideByDistance), true);
        SDL_GPUShader* pixelShader =
            makeShader(device, "float4 main() : SV_Target { return 1.0; }", false);
        SDL_GPUColorTargetDescription colour{};
        colour.format = kFormat;
        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = vertexShader;
        info.fragment_shader = pixelShader;
        info.rasterizer_state.enable_depth_clip = true;
        info.target_info.color_target_descriptions = &colour;
        info.target_info.num_color_targets = 1;

        if (vertexShader != nullptr && pixelShader != nullptr) {
            pipeline_ = SDL_CreateGPUGraphicsPipeline(device, &info);
        }

        SDL_ReleaseGPUShader(device, vertexShader);
        SDL_ReleaseGPUShader(device, pixelShader);

        SDL_GPUTextureCreateInfo pictureInfo{};
        pictureInfo.format = kFormat;
        pictureInfo.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        pictureInfo.width = kWidth;
        pictureInfo.height = kHeight;
        pictureInfo.layer_count_or_depth = 1;
        pictureInfo.num_levels = 1;
        picture_ = SDL_CreateGPUTexture(device, &pictureInfo);

        SDL_GPUBufferCreateInfo cornerInfo{};
        cornerInfo.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
        cornerInfo.size = sizeof(std::array<Corner, 3>);
        corners_ = SDL_CreateGPUBuffer(device, &cornerInfo);

        SDL_GPUTransferBufferCreateInfo transferInfo{};
        transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        transferInfo.size = cornerInfo.size;
        upload_ = SDL_CreateGPUTransferBuffer(device, &transferInfo);
        transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        transferInfo.size = kWidth * kHeight * 4;
        download_ = SDL_CreateGPUTransferBuffer(device, &transferInfo);
    }

    ~Drawer() {
        SDL_ReleaseGPUTransferBuffer(device_, download_);
        SDL_ReleaseGPUTransferBuffer(device_, upload_);
        SDL_ReleaseGPUBuffer(device_, corners_);
        SDL_ReleaseGPUTexture(device_, picture_);
        SDL_ReleaseGPUGraphicsPipeline(device_, pipeline_);
    }

    // stretch: how far the scene is stretched sideways, as on a wide screen.
    // Empty if it could not be drawn.
    std::vector<std::uint32_t> draw(const std::array<Corner, 3>& triangle, float stretch) {
        void* mapped =
            pipeline_ != nullptr ? SDL_MapGPUTransferBuffer(device_, upload_, true) : nullptr;
        if (mapped == nullptr) {
            return {};
        }
        std::memcpy(mapped, &triangle, sizeof(triangle));
        SDL_UnmapGPUTransferBuffer(device_, upload_);

        SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device_);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        const SDL_GPUTransferBufferLocation from{upload_, 0};
        const SDL_GPUBufferRegion to{corners_, 0, sizeof(triangle)};
        SDL_UploadToGPUBuffer(copy, &from, &to, true);
        SDL_EndGPUCopyPass(copy);

        SDL_GPUColorTargetInfo target{};
        target.texture = picture_;
        target.load_op = SDL_GPU_LOADOP_CLEAR;
        target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &target, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(pass, pipeline_);
        SDL_BindGPUVertexStorageBuffers(pass, 0, &corners_, 1);
        Uniforms uniforms;
        uniforms.screen[3] = stretch;
        uniforms.attributes[0] = {0, sizeof(Corner), kFloatNumbers, 4};
        SDL_PushGPUVertexUniformData(commands, 0, &uniforms, sizeof(uniforms));
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);

        copy = SDL_BeginGPUCopyPass(commands);
        SDL_GPUTextureRegion region{};
        region.texture = picture_;
        region.w = kWidth;
        region.h = kHeight;
        region.d = 1;
        const SDL_GPUTextureTransferInfo pixels{download_, 0, 0, 0};
        SDL_DownloadFromGPUTexture(copy, &region, &pixels);
        SDL_EndGPUCopyPass(copy);
        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
        SDL_WaitForGPUFences(device_, true, &fence, 1);
        SDL_ReleaseGPUFence(device_, fence);

        std::vector<std::uint32_t> result(std::size_t{kWidth} * kHeight);
        if (const void* read = SDL_MapGPUTransferBuffer(device_, download_, false)) {
            std::memcpy(result.data(), read, result.size() * sizeof(result[0]));
            SDL_UnmapGPUTransferBuffer(device_, download_);
        }
        return result;
    }

  private:
    SDL_GPUDevice* device_;
    SDL_GPUGraphicsPipeline* pipeline_ = nullptr;
    SDL_GPUTexture* picture_ = nullptr;
    SDL_GPUBuffer* corners_ = nullptr;
    SDL_GPUTransferBuffer* upload_ = nullptr;
    SDL_GPUTransferBuffer* download_ = nullptr;
};

std::size_t pixelsDrawn(const std::vector<std::uint32_t>& picture) {
    std::size_t count = 0;
    for (const std::uint32_t pixel : picture) {
        count += (pixel & 0xFFu) != 0 ? 1 : 0;
    }
    return count;
}

std::size_t pixelsThatDiffer(const std::vector<std::uint32_t>& a,
                             const std::vector<std::uint32_t>& b) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        count += a[i] != b[i] ? 1 : 0;
    }
    return count;
}

// Draws the ground with its nearest corner exactly this far ahead, and again a
// hair's breadth further. The two pictures must look the same.
void looksTheSameAHairFurther(Drawer& drawer, float ahead, float stretch) {
    constexpr float kHair = 0.0001f;
    const auto ground = [](float nearest) {
        return std::array{groundCorner(-3000, 5000), groundCorner(3000, 5000),
                          groundCorner(40, nearest)};
    };

    const std::vector<std::uint32_t> exactly = drawer.draw(ground(ahead), stretch);
    const std::vector<std::uint32_t> further = drawer.draw(ground(ahead + kHair), stretch);
    CHECK(!exactly.empty() && !further.empty());
    if (exactly.empty() || further.empty()) {
        std::printf("Could not draw: %s\n", SDL_GetError());
        return;
    }

    const std::size_t drawn = pixelsDrawn(further);
    const std::size_t differ = pixelsThatDiffer(exactly, further);
    std::printf("Corner %g ahead, stretched %g times: %zu pixels of ground, %zu differ\n", ahead,
                stretch, drawn, differ);
    CHECK(drawn > kWidth * kHeight / 8);
    CHECK(differ < kWidth);
}

} // namespace

int main() {
    // No window is needed, and a computer that builds ReTricky may have none.
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen,dummy");
    SDL_GPUDevice* device = SDL_Init(SDL_INIT_VIDEO)
                                ? SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_DXBC, false, nullptr)
                                : nullptr;
    if (device == nullptr) {
        std::printf("Not tested, there is no graphics card: %s\n", SDL_GetError());
        return 0;
    }

    std::printf("Drawn by %s\n",
                SDL_GetStringProperty(SDL_GetGPUDeviceProperties(device),
                                      SDL_PROP_GPU_DEVICE_NAME_STRING, "an unknown card"));
    {
        constexpr float kWideScreen = 8.0f / 3.0f; // 32:9
        Drawer drawer(device);

        for (const float stretch : {1.0f, kWideScreen}) {
            looksTheSameAHairFurther(drawer, 0.0f, stretch);
            looksTheSameAHairFurther(drawer, -0.0f, stretch);
            looksTheSameAHairFurther(drawer, 1.0f, stretch); // As menus have it.
        }
    }

    SDL_DestroyGPUDevice(device);
    return simple_test::finish();
}
