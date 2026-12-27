// Draws a picture with more changes of texture than SDL's Direct3D 12 drawer
// has places for in its list of samplers, and checks that no draw is missing.
// See cmake/ReuseSamplers.cmake.
//
// The picture is a row of squares, each one pixel in size. Their corners are
// in a buffer the vertex shader reads, as in the game, and they take turns
// with two textures. Needs a graphics card; passes without one. Windows' own
// software drawer forgives the mistake this looks for, so only a run on a real
// card says much.

#include "simple_test.h"

#include <SDL3/SDL.h>
#include <d3dcompiler.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

constexpr Uint32 kSide = 64;
constexpr Uint32 kSquares = kSide * kSide; // Well over 2048 places, 4 a square.
constexpr Uint32 kTextures = 4;            // Read by each draw, as in the game.
constexpr Uint32 kCorners = 6;
constexpr SDL_GPUTextureFormat kFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

// SDL's places for what shaders read: space0 for a vertex shader's buffers and
// space1 for its uniforms, space2 for a pixel shader's textures and samplers.
constexpr const char* kVertexShader = R"(
ByteAddressBuffer corners : register(t0, space0);
cbuffer Square : register(b0, space1) { uint firstCorner; };
float4 main(uint number : SV_VertexID) : SV_Position {
    return float4(asfloat(corners.Load2((firstCorner + number) * 8)), 0, 1);
}
)";
constexpr const char* kPixelShader = R"(
Texture2D<float4> pictures[4] : register(t0, space2);
SamplerState samplers[4] : register(s0, space2);
float4 main() : SV_Target {
    return pictures[0].Sample(samplers[0], 0.5) * pictures[1].Sample(samplers[1], 0.5) *
           pictures[2].Sample(samplers[2], 0.5) * pictures[3].Sample(samplers[3], 0.5);
}
)";

SDL_GPUShader* makeShader(SDL_GPUDevice* device, const char* source, SDL_GPUShaderStage stage) {
    const bool vertex = stage == SDL_GPU_SHADERSTAGE_VERTEX;
    ID3DBlob* code = nullptr;
    ID3DBlob* errors = nullptr;
    if (FAILED(D3DCompile(source, std::strlen(source), nullptr, nullptr, nullptr, "main",
                          vertex ? "vs_5_1" : "ps_5_1", 0, 0, &code, &errors))) {
        std::printf("%s\n", errors != nullptr ? static_cast<char*>(errors->GetBufferPointer())
                                              : "The shader was not compiled");
        return nullptr;
    }

    SDL_GPUShaderCreateInfo info{};
    info.code = static_cast<const Uint8*>(code->GetBufferPointer());
    info.code_size = code->GetBufferSize();
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_DXBC;
    info.stage = stage;
    info.num_samplers = vertex ? 0 : kTextures;
    info.num_storage_buffers = vertex ? 1 : 0;
    info.num_uniform_buffers = vertex ? 1 : 0;
    SDL_GPUShader* shader = SDL_CreateGPUShader(device, &info);
    code->Release();
    return shader;
}

SDL_GPUTexture* makeTexture(SDL_GPUDevice* device, Uint32 side, SDL_GPUTextureUsageFlags usage) {
    SDL_GPUTextureCreateInfo info{};
    info.format = kFormat;
    info.usage = usage;
    info.width = info.height = side;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    return SDL_CreateGPUTexture(device, &info);
}

SDL_GPUGraphicsPipeline* makePipeline(SDL_GPUDevice* device) {
    SDL_GPUShader* vertexShader = makeShader(device, kVertexShader, SDL_GPU_SHADERSTAGE_VERTEX);
    SDL_GPUShader* pixelShader = makeShader(device, kPixelShader, SDL_GPU_SHADERSTAGE_FRAGMENT);
    if (vertexShader == nullptr || pixelShader == nullptr) {
        return nullptr;
    }

    SDL_GPUColorTargetDescription colour{};
    colour.format = kFormat;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vertexShader;
    info.fragment_shader = pixelShader;
    info.target_info.color_target_descriptions = &colour;
    info.target_info.num_color_targets = 1;
    SDL_GPUGraphicsPipeline* pipeline = SDL_CreateGPUGraphicsPipeline(device, &info);
    SDL_ReleaseGPUShader(device, vertexShader);
    SDL_ReleaseGPUShader(device, pixelShader);
    return pipeline;
}

// The corners of all squares, from the top left, row by row.
std::vector<float> squareCorners() {
    std::vector<float> corners;
    constexpr float kSize = 2.0f / kSide;
    for (Uint32 i = 0; i < kSquares; ++i) {
        const float left = -1.0f + kSize * static_cast<float>(i % kSide);
        const float top = 1.0f - kSize * static_cast<float>(i / kSide);
        const float right = left + kSize;
        const float bottom = top - kSize;
        corners.insert(corners.end(), {left, top, right, top, left, bottom, //
                                       right, top, right, bottom, left, bottom});
    }
    return corners;
}

// The picture's pixels, read back from the graphics card. Empty if it could
// not be drawn.
std::vector<std::uint32_t> drawSquares(SDL_GPUDevice* device) {
    SDL_GPUGraphicsPipeline* pipeline = makePipeline(device);
    SDL_GPUTexture* picture = makeTexture(device, kSide, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
    const std::array<SDL_GPUTexture*, 2> white = {
        makeTexture(device, 1, SDL_GPU_TEXTUREUSAGE_SAMPLER),
        makeTexture(device, 1, SDL_GPU_TEXTUREUSAGE_SAMPLER)};
    const SDL_GPUSamplerCreateInfo plain{};
    SDL_GPUSampler* sampler = SDL_CreateGPUSampler(device, &plain);

    const std::vector<float> corners = squareCorners();
    const auto cornerBytes = static_cast<Uint32>(corners.size() * sizeof(float));
    SDL_GPUBufferCreateInfo bufferInfo{};
    bufferInfo.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
    bufferInfo.size = cornerBytes;
    SDL_GPUBuffer* buffer = SDL_CreateGPUBuffer(device, &bufferInfo);

    SDL_GPUTransferBufferCreateInfo uploadInfo{};
    uploadInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    uploadInfo.size = cornerBytes + 4; // The corners, then a white pixel.
    SDL_GPUTransferBuffer* upload = SDL_CreateGPUTransferBuffer(device, &uploadInfo);
    SDL_GPUTransferBufferCreateInfo downloadInfo{};
    downloadInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    downloadInfo.size = kSquares * 4;
    SDL_GPUTransferBuffer* download = SDL_CreateGPUTransferBuffer(device, &downloadInfo);
    if (pipeline == nullptr || picture == nullptr || white[0] == nullptr || white[1] == nullptr ||
        sampler == nullptr || buffer == nullptr || upload == nullptr || download == nullptr) {
        std::printf("%s\n", SDL_GetError());
        return {};
    }

    auto* mapped = static_cast<std::byte*>(SDL_MapGPUTransferBuffer(device, upload, false));
    std::memcpy(mapped, corners.data(), cornerBytes);
    std::memset(mapped + cornerBytes, 0xFF, 4);
    SDL_UnmapGPUTransferBuffer(device, upload);

    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    const SDL_GPUTransferBufferLocation cornerSource{upload, 0};
    const SDL_GPUBufferRegion cornerPlace{buffer, 0, cornerBytes};
    SDL_UploadToGPUBuffer(copy, &cornerSource, &cornerPlace, false);
    for (SDL_GPUTexture* texture : white) {
        SDL_GPUTextureTransferInfo source{};
        source.transfer_buffer = upload;
        source.offset = cornerBytes;
        SDL_GPUTextureRegion place{};
        place.texture = texture;
        place.w = place.h = place.d = 1;
        SDL_UploadToGPUTexture(copy, &source, &place, false);
    }
    SDL_EndGPUCopyPass(copy);

    SDL_GPUColorTargetInfo target{};
    target.texture = picture;
    target.load_op = SDL_GPU_LOADOP_CLEAR; // To black, see-through.
    target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &target, 1, nullptr);
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    SDL_BindGPUVertexStorageBuffers(pass, 0, &buffer, 1);
    for (Uint32 i = 0; i < kSquares; ++i) {
        std::array<SDL_GPUTextureSamplerBinding, kTextures> textures;
        textures.fill({white[i % 2], sampler});
        SDL_BindGPUFragmentSamplers(pass, 0, textures.data(), kTextures);
        const Uint32 firstCorner = i * kCorners;
        SDL_PushGPUVertexUniformData(commands, 0, &firstCorner, sizeof(firstCorner));
        SDL_DrawGPUPrimitives(pass, kCorners, 1, 0, 0);
    }
    SDL_EndGPURenderPass(pass);

    copy = SDL_BeginGPUCopyPass(commands);
    SDL_GPUTextureRegion whole{};
    whole.texture = picture;
    whole.w = whole.h = kSide;
    whole.d = 1;
    SDL_GPUTextureTransferInfo destination{};
    destination.transfer_buffer = download;
    SDL_DownloadFromGPUTexture(copy, &whole, &destination);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
    if (fence == nullptr || !SDL_WaitForGPUFences(device, true, &fence, 1)) {
        std::printf("%s\n", SDL_GetError());
        return {};
    }
    SDL_ReleaseGPUFence(device, fence);

    std::vector<std::uint32_t> pixels(kSquares);
    std::memcpy(pixels.data(), SDL_MapGPUTransferBuffer(device, download, false), kSquares * 4);
    SDL_UnmapGPUTransferBuffer(device, download);
    return pixels;
}

} // namespace

int main() {
    // No window is needed, and a computer that builds ReTricky may have none.
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen,dummy");
    SDL_GPUDevice* device =
        SDL_Init(SDL_INIT_VIDEO)
            ? SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_DXBC, false, "direct3d12")
            : nullptr;
    if (device == nullptr) {
        std::printf("Not tested, there is no graphics card: %s\n", SDL_GetError());
        return 0;
    }
    std::printf("Drawn by %s\n",
                SDL_GetStringProperty(SDL_GetGPUDeviceProperties(device),
                                      SDL_PROP_GPU_DEVICE_NAME_STRING, "an unknown card"));

    const std::vector<std::uint32_t> pixels = drawSquares(device);
    CHECK(pixels.size() == kSquares);
    std::size_t missing = 0;
    for (std::size_t i = 0; i < pixels.size(); ++i) {
        if (pixels[i] != 0xFFFFFFFF) {
            if (missing == 0) {
                std::printf("The first square missing is %zu\n", i);
            }
            ++missing;
        }
    }
    std::printf("%zu of %u squares are missing\n", missing, kSquares);
    CHECK(missing == 0);
    SDL_DestroyGPUDevice(device);
    return simple_test::finish();
}
