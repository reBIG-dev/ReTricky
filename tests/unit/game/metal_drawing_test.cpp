// Draws with ReTricky's shaders on a Mac, to see that Metal takes them all and that the
// ones written for the game's own (metal_shader.h) give the same picture as the general
// shaders. Passes without a graphics card.

#include "combiner_shader.h"
#include "metal_shader.h"
#include "program_shader.h"
#include "vertex_program.h"

#include "simple_test.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <span>
#include <string>
#include <vector>

namespace {

constexpr Uint32 kSize = 64; // The picture's width and height.
constexpr SDL_GPUTextureFormat kFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
constexpr int kTextures = 4;
constexpr int kTries = 240; // Pixel shaders and vertex programs made up at random.
// How far two pictures may be apart, in steps of 255. The two shaders do the same sums,
// but the compiler may put them in another order.
constexpr int kAllowedDifference = 2;

using Words = std::vector<std::uint32_t>;
using Four = std::array<float, 4>;
using Picture = std::vector<std::uint8_t>;

const std::filesystem::path kShaders = SHADERS_FOLDER;

// ---- What the shaders read ----

// A vertex as screen.vert.hlsl takes it.
struct ScreenVertex {
    Four position, diffuse, specular;
    std::array<Four, kTextures> texture;
};

struct ScreenUniforms {
    float width = kSize, height = kSize, leftMargin = 0, sceneStretch = 1;
};

// Draw in program.vert.hlsl.
struct ProgramUniforms {
    std::uint32_t programStart = 0;
    std::uint32_t instructionCount = 0;
    std::uint32_t constantsStart = 0;
    std::uint32_t drawsPoints = 0;
    Four screen = {kSize, kSize, 0, 1};
    Four textureScaleU = {1, 1, 1, 1};
    Four textureScaleV = {1, 1, 1, 1};
    std::array<std::array<std::uint32_t, 4>, 16> attributes = {};
    std::array<Four, 16> attributeValues = {};
};

// Combiners in screen.frag.hlsl.
struct CombinerUniforms {
    std::array<std::uint32_t, 8> rgbInputs = {}, alphaInputs = {}, rgbOutputs = {},
                                 alphaOutputs = {};
    std::array<Four, 8> constant0 = {}, constant1 = {};
    std::array<std::uint32_t, 4> setup = {};
    Four finalConstant0 = {0.3f, 0.6f, 0.9f, 0.5f};
    Four finalConstant1 = {0.8f, 0.1f, 0.4f, 0.7f};
    Four fogColour = {0.5f, 0.6f, 0.7f, 1.0f};
    std::array<std::uint32_t, 4> options = {};
    Four fogRange = {0, 1, 1, 1};
};

// ---- Shaders ----

std::string readText(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

SDL_GPUShader* makeShader(SDL_GPUDevice* device, const std::string& metal, bool vertex,
                          Uint32 textures, Uint32 buffers) {
    SDL_GPUShaderCreateInfo info{};
    info.code = reinterpret_cast<const Uint8*>(metal.data());
    info.code_size = metal.size();
    info.entrypoint = metal_shader::kEntryPoint;
    info.format = SDL_GPU_SHADERFORMAT_MSL;
    info.stage = vertex ? SDL_GPU_SHADERSTAGE_VERTEX : SDL_GPU_SHADERSTAGE_FRAGMENT;
    info.num_samplers = textures;
    info.num_storage_buffers = buffers;
    info.num_uniform_buffers = 1;
    SDL_GPUShader* shader = SDL_CreateGPUShader(device, &info);
    if (shader == nullptr) {
        std::printf("Metal did not take a shader: %s\n%s\n", SDL_GetError(), metal.c_str());
    }
    return shader;
}

SDL_GPUShader* generalShader(SDL_GPUDevice* device, const char* name, bool vertex, Uint32 textures,
                             Uint32 buffers) {
    return makeShader(device, readText(kShaders / "compiled" / name), vertex, textures, buffers);
}

SDL_GPUShader* ownShader(SDL_GPUDevice* device, const std::string& hlsl, bool vertex,
                         Uint32 textures, Uint32 buffers) {
    return makeShader(device, metal_shader::fromHlsl(hlsl, vertex), vertex, textures, buffers);
}

// Shows what a vertex shader handed over: every number has a part in the colour.
constexpr const char* kShowNumbers = R"(#include <metal_stdlib>
using namespace metal;
struct Input
{
    float4 diffuse [[user(locn0)]];
    float4 specular [[user(locn1)]];
    float4 texture0 [[user(locn2)]];
    float4 texture3 [[user(locn5)]];
    float4 fog [[user(locn6)]];
};
float4 squashed(float4 numbers) { return 0.5 + 0.5 * numbers / (1.0 + abs(numbers)); }
fragment float4 main0(Input input [[stage_in]])
{
    return 0.2 * (input.diffuse + input.specular + squashed(input.texture0)
                  + squashed(input.texture3) + squashed(input.fog));
}
)";

// ---- Drawing ----

// What one draw needs. Without vertices, the vertex shader reads frameData.
struct Draw {
    SDL_GPUShader* vertexShader = nullptr;
    SDL_GPUShader* pixelShader = nullptr;
    std::span<const ScreenVertex> vertices;
    std::span<const std::uint32_t> frameData;
    std::span<const std::byte> vertexUniforms;
    std::span<const std::byte> pixelUniforms;
};

template <typename Uniforms> std::span<const std::byte> bytesOf(const Uniforms& uniforms) {
    return std::as_bytes(std::span(&uniforms, 1));
}

class Drawer {
  public:
    explicit Drawer(SDL_GPUDevice* device) : device_(device) {
        picture_ = makeTexture(SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
        SDL_GPUSamplerCreateInfo samplerInfo{};
        samplerInfo.min_filter = SDL_GPU_FILTER_LINEAR;
        samplerInfo.mag_filter = SDL_GPU_FILTER_LINEAR;
        sampler_ = SDL_CreateGPUSampler(device, &samplerInfo);

        std::mt19937 random(1);
        SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        for (SDL_GPUTexture*& texture : textures_) {
            texture = makeTexture(SDL_GPU_TEXTUREUSAGE_SAMPLER);
            std::vector<std::uint32_t> pixels(std::size_t{kSize} * kSize);
            std::generate(pixels.begin(), pixels.end(),
                          [&random] { return static_cast<std::uint32_t>(random()); });
            SDL_GPUTransferBuffer* upload = filledUpload(std::as_bytes(std::span(pixels)));
            const SDL_GPUTextureTransferInfo from{upload, 0, 0, 0};
            const SDL_GPUTextureRegion to = wholeOf(texture);
            SDL_UploadToGPUTexture(copy, &from, &to, false);
            SDL_ReleaseGPUTransferBuffer(device, upload);
        }
        SDL_EndGPUCopyPass(copy);
        SDL_SubmitGPUCommandBuffer(commands);
    }

    ~Drawer() {
        for (SDL_GPUTexture* texture : textures_) {
            SDL_ReleaseGPUTexture(device_, texture);
        }
        SDL_ReleaseGPUSampler(device_, sampler_);
        SDL_ReleaseGPUTexture(device_, picture_);
    }

    // Empty if it could not be drawn.
    Picture draw(const Draw& what) {
        SDL_GPUGraphicsPipeline* pipeline = makePipeline(what);
        if (pipeline == nullptr) {
            std::printf("Metal did not take a pair of shaders: %s\n", SDL_GetError());
            return {};
        }

        const bool readsVertices = !what.vertices.empty();
        const std::span<const std::byte> data =
            readsVertices ? std::as_bytes(what.vertices) : std::as_bytes(what.frameData);
        SDL_GPUBufferCreateInfo bufferInfo{};
        bufferInfo.usage =
            readsVertices ? SDL_GPU_BUFFERUSAGE_VERTEX : SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
        bufferInfo.size = static_cast<Uint32>(data.size());
        SDL_GPUBuffer* buffer = SDL_CreateGPUBuffer(device_, &bufferInfo);
        SDL_GPUTransferBuffer* upload = filledUpload(data);

        SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device_);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        const SDL_GPUTransferBufferLocation from{upload, 0};
        const SDL_GPUBufferRegion to{buffer, 0, bufferInfo.size};
        SDL_UploadToGPUBuffer(copy, &from, &to, false);
        SDL_EndGPUCopyPass(copy);

        SDL_GPUColorTargetInfo target{};
        target.texture = picture_;
        target.load_op = SDL_GPU_LOADOP_CLEAR;
        target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &target, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        if (readsVertices) {
            const SDL_GPUBufferBinding binding{buffer, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &binding, 1);
        } else {
            SDL_BindGPUVertexStorageBuffers(pass, 0, &buffer, 1);
        }

        std::array<SDL_GPUTextureSamplerBinding, kTextures> bindings{};
        for (std::size_t i = 0; i < bindings.size(); ++i) {
            bindings[i] = {textures_[i], sampler_};
        }
        SDL_BindGPUFragmentSamplers(pass, 0, bindings.data(), kTextures);
        SDL_PushGPUVertexUniformData(commands, 0, what.vertexUniforms.data(),
                                     static_cast<Uint32>(what.vertexUniforms.size()));
        if (!what.pixelUniforms.empty()) {
            SDL_PushGPUFragmentUniformData(commands, 0, what.pixelUniforms.data(),
                                           static_cast<Uint32>(what.pixelUniforms.size()));
        }
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);

        Picture result = readBack(commands);
        SDL_ReleaseGPUTransferBuffer(device_, upload);
        SDL_ReleaseGPUBuffer(device_, buffer);
        SDL_ReleaseGPUGraphicsPipeline(device_, pipeline);
        return result;
    }

  private:
    SDL_GPUTexture* makeTexture(SDL_GPUTextureUsageFlags usage) {
        SDL_GPUTextureCreateInfo info{};
        info.format = kFormat;
        info.usage = usage;
        info.width = kSize;
        info.height = kSize;
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        return SDL_CreateGPUTexture(device_, &info);
    }

    static SDL_GPUTextureRegion wholeOf(SDL_GPUTexture* texture) {
        SDL_GPUTextureRegion region{};
        region.texture = texture;
        region.w = kSize;
        region.h = kSize;
        region.d = 1;
        return region;
    }

    SDL_GPUTransferBuffer* filledUpload(std::span<const std::byte> data) {
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        info.size = static_cast<Uint32>(data.size());
        SDL_GPUTransferBuffer* upload = SDL_CreateGPUTransferBuffer(device_, &info);
        if (void* mapped = SDL_MapGPUTransferBuffer(device_, upload, false)) {
            std::memcpy(mapped, data.data(), data.size());
            SDL_UnmapGPUTransferBuffer(device_, upload);
        }
        return upload;
    }

    SDL_GPUGraphicsPipeline* makePipeline(const Draw& what) {
        SDL_GPUColorTargetDescription colour{};
        colour.format = kFormat;
        SDL_GPUVertexBufferDescription vertexBuffer{};
        vertexBuffer.pitch = sizeof(ScreenVertex);
        std::array<SDL_GPUVertexAttribute, sizeof(ScreenVertex) / sizeof(Four)> attributes{};
        for (Uint32 i = 0; i < attributes.size(); ++i) {
            attributes[i].location = i;
            attributes[i].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
            attributes[i].offset = i * static_cast<Uint32>(sizeof(Four));
        }

        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = what.vertexShader;
        info.fragment_shader = what.pixelShader;
        info.target_info.color_target_descriptions = &colour;
        info.target_info.num_color_targets = 1;
        if (!what.vertices.empty()) {
            info.vertex_input_state.vertex_buffer_descriptions = &vertexBuffer;
            info.vertex_input_state.num_vertex_buffers = 1;
            info.vertex_input_state.vertex_attributes = attributes.data();
            info.vertex_input_state.num_vertex_attributes = attributes.size();
        }
        const bool hasBoth = what.vertexShader != nullptr && what.pixelShader != nullptr;
        return hasBoth ? SDL_CreateGPUGraphicsPipeline(device_, &info) : nullptr;
    }

    Picture readBack(SDL_GPUCommandBuffer* commands) {
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        info.size = kSize * kSize * 4;
        SDL_GPUTransferBuffer* download = SDL_CreateGPUTransferBuffer(device_, &info);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        const SDL_GPUTextureRegion from = wholeOf(picture_);
        const SDL_GPUTextureTransferInfo to{download, 0, 0, 0};
        SDL_DownloadFromGPUTexture(copy, &from, &to);
        SDL_EndGPUCopyPass(copy);
        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
        SDL_WaitForGPUFences(device_, true, &fence, 1);
        SDL_ReleaseGPUFence(device_, fence);

        Picture result(info.size);
        if (const void* read = SDL_MapGPUTransferBuffer(device_, download, false)) {
            std::memcpy(result.data(), read, result.size());
            SDL_UnmapGPUTransferBuffer(device_, download);
        }
        SDL_ReleaseGPUTransferBuffer(device_, download);
        return result;
    }

    SDL_GPUDevice* device_;
    SDL_GPUTexture* picture_ = nullptr;
    SDL_GPUSampler* sampler_ = nullptr;
    std::array<SDL_GPUTexture*, kTextures> textures_ = {};
};

// ---- Comparing ----

struct Comparison {
    bool drawn = false;
    int mostApart = 0; // Of all colours of all pixels, in steps of 255.
    bool blank = true; // Whether the first picture has only one colour.
};

Comparison compare(const Picture& general, const Picture& own) {
    Comparison result;
    result.drawn = !general.empty() && general.size() == own.size();
    for (std::size_t i = 0; result.drawn && i < general.size(); ++i) {
        result.mostApart = std::max(result.mostApart, std::abs(general[i] - own[i]));
        result.blank = result.blank && general[i] == general[i % 4];
    }
    return result;
}

// A triangle over the whole picture, with other numbers at each corner.
std::array<ScreenVertex, 3> bigTriangle() {
    constexpr float kFar = 2.0f * kSize;
    const std::array<std::array<float, 2>, 3> corners = {{{0, 0}, {kFar, 0}, {0, kFar}}};
    std::array<ScreenVertex, 3> vertices{};
    std::mt19937 random(2);
    std::uniform_real_distribution<float> part(0.0f, 1.0f);
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        ScreenVertex& vertex = vertices[i];
        vertex.position = {corners[i][0], corners[i][1], 0.5f, 1.0f / (1.0f + part(random))};
        for (std::size_t c = 0; c < 4; ++c) {
            vertex.diffuse[c] = part(random);
            vertex.specular[c] = part(random);
        }
        for (Four& texture : vertex.texture) {
            texture = {part(random), part(random), part(random), 1.0f + part(random)};
        }
    }
    return vertices;
}

// ---- The tests ----

SDL_GPUDevice* device = nullptr;

void metalTakesEveryCompiledShader() {
    int count = 0;
    for (const auto& file : std::filesystem::directory_iterator(kShaders / "compiled")) {
        if (file.path().extension() != ".msl") {
            continue;
        }
        const bool vertex = file.path().stem().extension() == ".vert";
        SDL_GPUShader* shader = makeShader(device, readText(file.path()), vertex, 0, 0);
        CHECK(shader != nullptr);
        SDL_ReleaseGPUShader(device, shader);
        ++count;
    }
    CHECK(count > 10);
}

void readyMadeVerticesLookTheSame() {
    Drawer drawer(device);
    const auto vertices = bigTriangle();
    const ScreenUniforms uniforms;
    Draw draw;
    draw.vertices = vertices;
    draw.vertexUniforms = bytesOf(uniforms);
    draw.pixelShader = makeShader(device, kShowNumbers, false, 0, 0);
    draw.vertexShader = generalShader(device, "screen.vert.msl", true, 0, 0);
    const Picture general = drawer.draw(draw);
    SDL_ReleaseGPUShader(device, draw.vertexShader);
    draw.vertexShader = ownShader(device, readText(kShaders / "screen.vert.hlsl"), true, 0, 0);
    const Comparison result = compare(general, drawer.draw(draw));
    SDL_ReleaseGPUShader(device, draw.vertexShader);
    SDL_ReleaseGPUShader(device, draw.pixelShader);
    CHECK(result.drawn && !result.blank);
    CHECK(result.mostApart <= kAllowedDifference);
}

// A game pixel shader with settings made up at random, and its uniforms as
// gpu_drawer.cpp fills them in.
Words randomPixelShader(std::mt19937& random, CombinerUniforms& uniforms) {
    Words words(combiner_shader::kDefinitionWords);
    std::generate(words.begin(), words.end(),
                  [&random] { return static_cast<std::uint32_t>(random()); });
    constexpr std::array<std::uint32_t, 3> kModes = {0, 1, 4}; // None, a picture, pass-through.
    words[53] = (words[53] & 0x11100u) | (1 + random() % 8);
    words[54] = 0;
    for (std::uint32_t stage = 0; stage < kTextures; ++stage) {
        words[54] |= kModes[random() % kModes.size()] << (5 * stage);
    }

    std::uniform_real_distribution<float> part(0.0f, 1.0f);
    for (std::size_t stage = 0; stage < 8; ++stage) {
        uniforms.alphaInputs[stage] = words[stage];
        uniforms.alphaOutputs[stage] = words[26 + stage] & 0x3FFFFu;
        uniforms.rgbInputs[stage] = words[34 + stage];
        uniforms.rgbOutputs[stage] = words[45 + stage] & 0xFFFFFu;
        for (std::size_t c = 0; c < 4; ++c) {
            uniforms.constant0[stage][c] = part(random);
            uniforms.constant1[stage][c] = part(random);
        }
    }
    uniforms.setup = {words[8], words[9], words[53], words[54]};
    uniforms.options = {0, static_cast<std::uint32_t>(random() % 5),
                        static_cast<std::uint32_t>(random() % 9), 128};
    return words;
}

void pixelShadersLookTheSame() {
    Drawer drawer(device);
    const auto vertices = bigTriangle();
    const ScreenUniforms screen;
    Draw draw;
    draw.vertices = vertices;
    draw.vertexUniforms = bytesOf(screen);
    draw.vertexShader = generalShader(device, "screen.vert.msl", true, 0, 0);
    SDL_GPUShader* general = generalShader(device, "screen.frag.msl", false, kTextures, 0);

    std::mt19937 random(3);
    int notBlank = 0;
    for (int number = 0; number < kTries; ++number) {
        CombinerUniforms uniforms;
        Words words = randomPixelShader(random, uniforms);
        if (number == 0) { // The one for draws without a pixel shader.
            words.clear();
            uniforms.options = {1, 0, 0, 0};
            uniforms.setup[3] = 1;
        }

        draw.pixelUniforms = bytesOf(uniforms);
        draw.pixelShader = general;
        const Picture expected = drawer.draw(draw);
        draw.pixelShader =
            ownShader(device, combiner_shader::hlslShaderFor(words, uniforms.options[2] != 0),
                      false, kTextures, 0);
        const Comparison result = compare(expected, drawer.draw(draw));
        SDL_ReleaseGPUShader(device, draw.pixelShader);
        CHECK(result.drawn);
        CHECK(result.mostApart <= kAllowedDifference);
        if (result.mostApart > kAllowedDifference) {
            std::printf("Pixel shader %d is %d apart\n", number, result.mostApart);
        }
        notBlank += result.blank ? 0 : 1;
    }
    std::printf("%d of %d pixel shaders gave more than one colour\n", notBlank, kTries);
    // Most settings made up at random come to one colour for the whole picture.
    CHECK(notBlank > kTries / 8);
    SDL_ReleaseGPUShader(device, general);
    SDL_ReleaseGPUShader(device, draw.vertexShader);
}

// Instructions made up at random, then one that moves input 0 to the position.
Words randomProgram(std::mt19937& random) {
    constexpr int kInstructions = 10;
    constexpr std::array<std::uint32_t, 7> kOutputs = {3, 4, 5, 9, 10, 11, 12};
    Words words;
    for (int i = 0; i < kInstructions; ++i) {
        const auto any = [&random] { return static_cast<std::uint32_t>(random()); };
        const std::uint32_t operations = (any() % 8u) << 25 | (any() % 14u) << 21;
        std::uint32_t last = any() & ~0xFFFu; // The output is chosen below.
        last |= 1u << 11 | kOutputs[any() % kOutputs.size()] << 3 | (any() & 6u);
        words.insert(words.end(), {0, operations | (any() & 0x1FFFFFu), any(), last});
    }
    words.insert(words.end(), {0, (1u << 21) | 0x1Bu, 2u << 26, (0xFu << 12) | (1u << 11) | 1u});
    return words;
}

// Whether the program gives ordinary numbers for these vertices, worked out on the
// processor. Shaders may differ in what they make of infinity and "not a number".
bool givesOrdinaryNumbers(const Words& instructions, const vertex_program::Constants& constants,
                          std::span<const vertex_program::Inputs> vertices) {
    constexpr std::uint32_t kProgramMethod = 0x0B00; // As the game hands programs over.
    constexpr float kLarge = 10000.0f;
    Words commands;
    for (std::size_t i = 0; i < instructions.size(); i += 4) {
        commands.push_back(4u << 18 | kProgramMethod);
        const auto first = instructions.begin() + static_cast<std::ptrdiff_t>(i);
        commands.insert(commands.end(), first, first + 4);
    }

    const auto program = vertex_program::Program::fromCommands(commands);
    CHECK(program.size() == instructions.size() / 4);
    bool ordinary = true;
    for (const vertex_program::Inputs& inputs : vertices) {
        vertex_program::Constants copy = constants;
        vertex_program::Outputs outputs{};
        program.run(inputs, copy, outputs);
        for (const vertex_program::Vector& output : outputs) {
            for (int c = 0; c < 4; ++c) {
                ordinary = ordinary && std::abs(output[c]) < kLarge;
            }
        }
    }
    return ordinary;
}

void vertexProgramsLookTheSame() {
    Drawer drawer(device);
    SDL_GPUShader* general = generalShader(device, "program.vert.msl", true, 0, 1);
    Draw draw;
    draw.pixelShader = makeShader(device, kShowNumbers, false, 0, 0);

    constexpr std::uint32_t kFloatNumbers = 2; // Direct3D's number for this type.
    constexpr std::size_t kVertexWords = 16 * 4;
    std::mt19937 random(4);
    std::uniform_real_distribution<float> number(-3.0f, 3.0f);
    int notBlank = 0;
    int program = 0;
    while (program < kTries) {
        // The frame's data: the program, its constants and three vertices.
        Words data = randomProgram(random);
        const Words instructions = data;
        ProgramUniforms uniforms;
        uniforms.instructionCount = static_cast<std::uint32_t>(instructions.size() / 4);
        uniforms.constantsStart = static_cast<std::uint32_t>(data.size() * 4);
        const std::size_t constantWords = std::size_t{vertex_program::kConstantCount} * 4;
        const std::size_t verticesStart = data.size() + constantWords;
        data.resize(verticesStart + 3 * kVertexWords);
        for (std::size_t i = uniforms.constantsStart / 4; i < data.size(); ++i) {
            const float value = number(random);
            std::memcpy(&data[i], &value, sizeof(value));
        }
        const auto triangle = bigTriangle();
        for (std::size_t corner = 0; corner < triangle.size(); ++corner) {
            const Four position = {triangle[corner].position[0], triangle[corner].position[1], 0.5f,
                                   1.0f};
            std::memcpy(&data[verticesStart + corner * kVertexWords], &position, sizeof(position));
        }
        for (std::uint32_t i = 0; i < 16; ++i) {
            uniforms.attributes[i] = {static_cast<std::uint32_t>(verticesStart * 4) + i * 16,
                                      static_cast<std::uint32_t>(kVertexWords * 4), kFloatNumbers,
                                      4};
        }

        vertex_program::Constants constants{};
        std::array<vertex_program::Inputs, 3> vertices{};
        std::memcpy(&constants, &data[uniforms.constantsStart / 4], sizeof(constants));
        std::memcpy(&vertices, &data[verticesStart], sizeof(vertices));
        if (!givesOrdinaryNumbers(instructions, constants, vertices)) {
            continue;
        }

        ++program;
        draw.frameData = data;
        draw.vertexUniforms = bytesOf(uniforms);
        draw.vertexShader = general;
        const Picture expected = drawer.draw(draw);
        const std::vector<std::uint32_t> formats(16, kFloatNumbers << 8 | 4);
        draw.vertexShader =
            ownShader(device, vertex_program::hlslShaderFor(instructions, formats), true, 0, 1);
        const Comparison result = compare(expected, drawer.draw(draw));
        SDL_ReleaseGPUShader(device, draw.vertexShader);
        CHECK(result.drawn);
        CHECK(result.mostApart <= kAllowedDifference);
        if (result.mostApart > kAllowedDifference) {
            std::printf("Vertex program %d is %d apart\n", program, result.mostApart);
        }
        notBlank += result.blank ? 0 : 1;
    }
    std::printf("%d of %d vertex programs gave more than one colour\n", notBlank, kTries);
    CHECK(notBlank > kTries / 4);
    SDL_ReleaseGPUShader(device, draw.pixelShader);
    SDL_ReleaseGPUShader(device, general);
}

} // namespace

int main() {
    // No window is opened, but SDL only offers Metal together with the Mac's own windows.
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "cocoa");
    device = SDL_Init(SDL_INIT_VIDEO)
                 ? SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, false, nullptr)
                 : nullptr;
    if (device == nullptr) {
        std::printf("Not tested, there is no graphics card: %s\n", SDL_GetError());
        return 0;
    }

    std::printf("Drawn by %s\n",
                SDL_GetStringProperty(SDL_GetGPUDeviceProperties(device),
                                      SDL_PROP_GPU_DEVICE_NAME_STRING, "an unknown card"));
    RUN_TEST(metalTakesEveryCompiledShader);
    RUN_TEST(readyMadeVerticesLookTheSame);
    RUN_TEST(pixelShadersLookTheSame);
    RUN_TEST(vertexProgramsLookTheSame);
    SDL_DestroyGPUDevice(device);
    return simple_test::finish();
}
