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

#include "retricky/core/log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <string>

namespace game_window {

namespace {

// Textures not used for this many frames are removed from the GPU.
constexpr std::uint64_t kTextureUnusedFrames = 300;

// The vertex layout the shaders read (screen.vert.hlsl).
struct GpuVertex {
    float x, y, z, rhw;
    float red, green, blue, alpha;
    float u, v;
};

// Uniforms for screen.vert.hlsl.
struct ScreenUniforms {
    float width = kGameWidth;
    float height = kGameHeight;
    float unused[2] = {};
};

GpuVertex toGpuVertex(const Vertex& vertex) {
    const std::uint32_t argb = vertex.colour;
    return GpuVertex{vertex.x,
                     vertex.y,
                     vertex.z,
                     vertex.rhw,
                     static_cast<float>((argb >> 16) & 0xFF) / 255.0f,
                     static_cast<float>((argb >> 8) & 0xFF) / 255.0f,
                     static_cast<float>(argb & 0xFF) / 255.0f,
                     static_cast<float>(argb >> 24) / 255.0f,
                     vertex.u,
                     vertex.v};
}

// Two triangles covering the screen, for full-screen pictures.
std::vector<Vertex> fullScreenTriangles() {
    const float right = kGameWidth;
    const float bottom = kGameHeight;
    const Vertex topLeft{0, 0, 0, 1, 0xFFFFFFFF, 0, 0};
    const Vertex topRight{right, 0, 0, 1, 0xFFFFFFFF, 1, 0};
    const Vertex bottomLeft{0, bottom, 0, 1, 0xFFFFFFFF, 0, 1};
    const Vertex bottomRight{right, bottom, 0, 1, 0xFFFFFFFF, 1, 1};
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
        SDL_ReleaseGPUBuffer(device_, vertexBuffer_);
        SDL_ReleaseGPUTransferBuffer(device_, vertexUpload_);
        SDL_ReleaseGPUSampler(device_, sampler_);
        SDL_ReleaseGPUSampler(device_, pictureSampler_);
        SDL_ReleaseGPUGraphicsPipeline(device_, pipelineWithDepth_);
        SDL_ReleaseGPUGraphicsPipeline(device_, pipelineWithoutDepth_);
        SDL_ReleaseWindowFromGPUDevice(device_, window_);
        SDL_DestroyGPUDevice(device_);
    }

    // Makes everything that lasts the whole game. Returns false if something
    // could not be made (the reason is logged).
    bool start() {
        SDL_SetGPUSwapchainParameters(device_, window_, SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
                                      SDL_GPU_PRESENTMODE_VSYNC);
        if (!chooseDepthFormat() || !makePipelines() || !makeSamplers()) {
            return false;
        }
        white_ = makeTexture(1, 1, SDL_GPU_TEXTUREUSAGE_SAMPLER);
        if (white_ == nullptr) {
            return false;
        }
        const std::uint32_t whitePixel = 0xFFFFFFFF;
        SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device_);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        uploadPixels(copy, white_, &whitePixel, 1, 1);
        SDL_EndGPUCopyPass(copy);
        SDL_SubmitGPUCommandBuffer(commands);

        description_ = std::string("SDL GPU (") + SDL_GetGPUDeviceDriver(device_) + ")";
        return true;
    }

    void draw(const Frame& frame, std::uint64_t frameNumber, const char* screenshotFile) override {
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
            makePictureFor(windowHeight);
        }

        prepare(commands, frame, frameNumber);
        if (picture_ != nullptr) {
            drawBatches(commands, frame);
        }
        if (window != nullptr && picture_ != nullptr) {
            copyPictureToWindow(commands, window, windowWidth, windowHeight);
        }

        if (screenshotFile != nullptr && picture_ != nullptr) {
            submitAndSaveScreenshot(commands, screenshotFile);
        } else {
            SDL_SubmitGPUCommandBuffer(commands);
        }
        removeUnusedTextures(frameNumber);
    }

    const char* description() const override {
        return description_.c_str();
    }

  private:
    struct UploadedTexture {
        std::shared_ptr<const TextureImage> image; // Keeps the key alive.
        SDL_GPUTexture* texture = nullptr;
        std::uint64_t lastUsedFrame = 0;
    };

    // Where each batch's vertices are in the frame's vertex buffer, and the
    // texture it samples.
    struct PreparedBatch {
        Uint32 firstVertex = 0;
        Uint32 vertexCount = 0;
        SDL_GPUTexture* texture = nullptr;
        SDL_GPUSampler* sampler = nullptr;
    };

    void logGpuError(const char* what) {
        static int reported = 0;
        if (reported++ < 10) {
            retricky::core::logError("window", std::string(what) + ": " + SDL_GetError());
        }
    }

    bool chooseDepthFormat() {
        for (SDL_GPUTextureFormat format :
             {SDL_GPU_TEXTUREFORMAT_D24_UNORM, SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
              SDL_GPU_TEXTUREFORMAT_D16_UNORM}) {
            if (SDL_GPUTextureSupportsFormat(device_, format, SDL_GPU_TEXTURETYPE_2D,
                                             SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET)) {
                depthFormat_ = format;
                return true;
            }
        }
        retricky::core::logError("window", "The GPU has no depth buffer format SDL can use");
        return false;
    }

    SDL_GPUShader* makeShader(SDL_GPUShaderStage stage) {
        const bool vertex = stage == SDL_GPU_SHADERSTAGE_VERTEX;
        const SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(device_);
        SDL_GPUShaderCreateInfo info{};
        info.stage = stage;
        info.entrypoint = "main";
        if (formats & SDL_GPU_SHADERFORMAT_SPIRV) {
            info.format = SDL_GPU_SHADERFORMAT_SPIRV;
            info.code = vertex ? screen_vert_spv : screen_frag_spv;
            info.code_size = vertex ? sizeof(screen_vert_spv) : sizeof(screen_frag_spv);
        } else if (formats & SDL_GPU_SHADERFORMAT_DXIL) {
            info.format = SDL_GPU_SHADERFORMAT_DXIL;
            info.code = vertex ? screen_vert_dxil : screen_frag_dxil;
            info.code_size = vertex ? sizeof(screen_vert_dxil) : sizeof(screen_frag_dxil);
        } else if (formats & SDL_GPU_SHADERFORMAT_MSL) {
            info.format = SDL_GPU_SHADERFORMAT_MSL;
            info.code = vertex ? screen_vert_msl : screen_frag_msl;
            info.code_size = vertex ? sizeof(screen_vert_msl) : sizeof(screen_frag_msl);
            info.entrypoint = "main0"; // SPIRV-Cross names Metal entry points so.
        } else {
            retricky::core::logError("window", "The GPU takes no shader format ReTricky has");
            return nullptr;
        }
        info.num_uniform_buffers = vertex ? 1 : 0;
        info.num_samplers = vertex ? 0 : 1;
        SDL_GPUShader* shader = SDL_CreateGPUShader(device_, &info);
        if (shader == nullptr) {
            logGpuError("Could not make a shader");
        }
        return shader;
    }

    SDL_GPUGraphicsPipeline* makePipeline(SDL_GPUShader* vertexShader,
                                          SDL_GPUShader* fragmentShader, bool useDepth) {
        SDL_GPUVertexBufferDescription buffer{};
        buffer.slot = 0;
        buffer.pitch = sizeof(GpuVertex);
        buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

        SDL_GPUVertexAttribute attributes[3]{};
        attributes[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(GpuVertex, x)};
        attributes[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(GpuVertex, red)};
        attributes[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(GpuVertex, u)};

        // Blending as the game's menus use it: the alpha of what is drawn
        // decides how much of it covers what is behind. The game's own blend
        // settings come later.
        SDL_GPUColorTargetDescription target{};
        target.format = kPictureFormat;
        target.blend_state.enable_blend = true;
        target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = vertexShader;
        info.fragment_shader = fragmentShader;
        info.vertex_input_state.vertex_buffer_descriptions = &buffer;
        info.vertex_input_state.num_vertex_buffers = 1;
        info.vertex_input_state.vertex_attributes = attributes;
        info.vertex_input_state.num_vertex_attributes = 3;
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        info.depth_stencil_state.enable_depth_test = useDepth;
        info.depth_stencil_state.enable_depth_write = useDepth;
        info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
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

    bool makePipelines() {
        SDL_GPUShader* vertexShader = makeShader(SDL_GPU_SHADERSTAGE_VERTEX);
        SDL_GPUShader* fragmentShader = makeShader(SDL_GPU_SHADERSTAGE_FRAGMENT);
        if (vertexShader != nullptr && fragmentShader != nullptr) {
            pipelineWithDepth_ = makePipeline(vertexShader, fragmentShader, true);
            pipelineWithoutDepth_ = makePipeline(vertexShader, fragmentShader, false);
        }
        // The pipelines keep what they need of the shaders.
        SDL_ReleaseGPUShader(device_, vertexShader);
        SDL_ReleaseGPUShader(device_, fragmentShader);
        return pipelineWithDepth_ != nullptr && pipelineWithoutDepth_ != nullptr;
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

    SDL_GPUTexture* makeTexture(Uint32 width, Uint32 height, SDL_GPUTextureUsageFlags usage,
                                SDL_GPUTextureFormat format = kPictureFormat) {
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = format;
        info.usage = usage;
        info.width = width;
        info.height = height;
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        SDL_GPUTexture* texture = SDL_CreateGPUTexture(device_, &info);
        if (texture == nullptr) {
            logGpuError("Could not make a texture");
        }
        return texture;
    }

    // Copies RGBA pixels into a texture, as part of a copy pass.
    void uploadPixels(SDL_GPUCopyPass* copy, SDL_GPUTexture* texture, const void* pixels,
                      Uint32 width, Uint32 height) {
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
                makeTexture(image->width, image->height, SDL_GPU_TEXTUREUSAGE_SAMPLER);
            if (texture == nullptr) {
                return white_;
            }
            uploadPixels(copy, texture, image->pixels.data(), image->width, image->height);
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
            uploadPixels(copy, fullScreen_, picture->pixels.data(), picture->width,
                         picture->height);
            fullScreenImage_ = picture;
        }
        return fullScreen_;
    }

    // The game picture is drawn at the largest multiple of 640 x 480 that is
    // not taller than the window (at least 640 x 480), so it stays sharp.
    void makePictureFor(Uint32 windowHeight) {
        const Uint32 scale = std::max<Uint32>(1, windowHeight / kGameHeight);
        if (picture_ != nullptr && scale == pictureScale_) {
            return;
        }
        SDL_ReleaseGPUTexture(device_, picture_);
        SDL_ReleaseGPUTexture(device_, depth_);
        pictureScale_ = scale;
        const Uint32 width = kGameWidth * scale;
        const Uint32 height = kGameHeight * scale;
        picture_ = makeTexture(width, height,
                               SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
        depth_ =
            makeTexture(width, height, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, depthFormat_);
        if (picture_ == nullptr || depth_ == nullptr) {
            SDL_ReleaseGPUTexture(device_, picture_);
            SDL_ReleaseGPUTexture(device_, depth_);
            picture_ = nullptr;
            depth_ = nullptr;
            return;
        }
        retricky::core::logInfo("window", "Drawing the game at " + std::to_string(width) + " x " +
                                              std::to_string(height));
    }

    // Uploads the frame's new textures and all its vertices.
    void prepare(SDL_GPUCommandBuffer* commands, const Frame& frame, std::uint64_t frameNumber) {
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
        vertices_.clear();
        prepared_.clear();
        for (const Batch& batch : frame.batches) {
            PreparedBatch prepared;
            prepared.firstVertex = static_cast<Uint32>(vertices_.size());
            if (batch.kind == Batch::Kind::kFullScreen) {
                prepared.texture = fullScreenTextureFor(copy, batch.texture);
                prepared.sampler = pictureSampler_;
                for (const Vertex& vertex : fullScreenTriangles()) {
                    vertices_.push_back(toGpuVertex(vertex));
                }
            } else if (batch.kind == Batch::Kind::kTriangles) {
                prepared.texture = textureFor(copy, batch.texture, frameNumber);
                prepared.sampler = sampler_;
                for (const Vertex& vertex : batch.triangles) {
                    vertices_.push_back(toGpuVertex(vertex));
                }
            }
            prepared.vertexCount = static_cast<Uint32>(vertices_.size()) - prepared.firstVertex;
            prepared_.push_back(prepared);
        }
        uploadVertices(copy);
        SDL_EndGPUCopyPass(copy);
    }

    void uploadVertices(SDL_GPUCopyPass* copy) {
        if (vertices_.empty()) {
            return;
        }
        const Uint32 bytes = static_cast<Uint32>(vertices_.size() * sizeof(GpuVertex));
        if (bytes > vertexCapacity_) {
            // Grow to the next power of two, so this rarely happens.
            Uint32 capacity = 64 * 1024;
            while (capacity < bytes) {
                capacity *= 2;
            }
            SDL_ReleaseGPUBuffer(device_, vertexBuffer_);
            SDL_ReleaseGPUTransferBuffer(device_, vertexUpload_);
            SDL_GPUBufferCreateInfo bufferInfo{};
            bufferInfo.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
            bufferInfo.size = capacity;
            vertexBuffer_ = SDL_CreateGPUBuffer(device_, &bufferInfo);
            SDL_GPUTransferBufferCreateInfo transferInfo{};
            transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            transferInfo.size = capacity;
            vertexUpload_ = SDL_CreateGPUTransferBuffer(device_, &transferInfo);
            vertexCapacity_ = (vertexBuffer_ && vertexUpload_) ? capacity : 0;
            if (vertexCapacity_ == 0) {
                logGpuError("Could not make room for the frame's vertices");
                vertices_.clear();
                return;
            }
        }
        // Cycling lets the GPU finish the last frame while this one is filled.
        void* mapped = SDL_MapGPUTransferBuffer(device_, vertexUpload_, true);
        if (mapped == nullptr) {
            vertices_.clear();
            return;
        }
        std::memcpy(mapped, vertices_.data(), bytes);
        SDL_UnmapGPUTransferBuffer(device_, vertexUpload_);

        SDL_GPUTransferBufferLocation source{vertexUpload_, 0};
        SDL_GPUBufferRegion destination{vertexBuffer_, 0, bytes};
        SDL_UploadToGPUBuffer(copy, &source, &destination, true);
    }

    SDL_GPURenderPass* beginPicturePass(SDL_GPUCommandBuffer* commands,
                                        const SDL_FColor* clearColour) {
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
        depth.load_op = SDL_GPU_LOADOP_CLEAR;
        depth.store_op = SDL_GPU_STOREOP_STORE;
        depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;

        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &colour, 1, &depth);
        if (pass != nullptr && vertexCapacity_ != 0) {
            SDL_GPUBufferBinding binding{vertexBuffer_, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &binding, 1);
        }
        return pass;
    }

    void drawBatches(SDL_GPUCommandBuffer* commands, const Frame& frame) {
        const ScreenUniforms uniforms;
        SDL_PushGPUVertexUniformData(commands, 0, &uniforms, sizeof(uniforms));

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
            if (prepared.vertexCount == 0 || vertices_.empty()) {
                continue;
            }
            SDL_BindGPUGraphicsPipeline(pass, batch.useDepth ? pipelineWithDepth_
                                                             : pipelineWithoutDepth_);
            SDL_GPUTextureSamplerBinding texture{prepared.texture, prepared.sampler};
            SDL_BindGPUFragmentSamplers(pass, 0, &texture, 1);
            SDL_DrawGPUPrimitives(pass, prepared.vertexCount, 1, prepared.firstVertex, 0);
        }
        SDL_EndGPURenderPass(pass);
    }

    // Shows the game picture in the window at 4:3, with black bars.
    void copyPictureToWindow(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* window,
                             Uint32 windowWidth, Uint32 windowHeight) {
        const float scale = std::min(static_cast<float>(windowWidth) / kGameWidth,
                                     static_cast<float>(windowHeight) / kGameHeight);
        const auto width = static_cast<Uint32>(std::lround(kGameWidth * scale));
        const auto height = static_cast<Uint32>(std::lround(kGameHeight * scale));

        SDL_GPUBlitInfo blit{};
        blit.source.texture = picture_;
        blit.source.w = kGameWidth * pictureScale_;
        blit.source.h = kGameHeight * pictureScale_;
        blit.destination.texture = window;
        blit.destination.x = (windowWidth - width) / 2;
        blit.destination.y = (windowHeight - height) / 2;
        blit.destination.w = width;
        blit.destination.h = height;
        blit.load_op = SDL_GPU_LOADOP_CLEAR; // Black bars.
        blit.clear_color = SDL_FColor{0, 0, 0, 1};
        blit.filter = SDL_GPU_FILTER_LINEAR;
        SDL_BlitGPUTexture(commands, &blit);
    }

    void submitAndSaveScreenshot(SDL_GPUCommandBuffer* commands, const char* fileName) {
        const Uint32 width = kGameWidth * pictureScale_;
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

    void removeUnusedTextures(std::uint64_t frameNumber) {
        for (auto entry = textures_.begin(); entry != textures_.end();) {
            if (frameNumber - entry->second.lastUsedFrame > kTextureUnusedFrames) {
                SDL_ReleaseGPUTexture(device_, entry->second.texture);
                entry = textures_.erase(entry);
            } else {
                ++entry;
            }
        }
    }

    // RGBA, one byte each, as TextureImage holds its pixels.
    static constexpr SDL_GPUTextureFormat kPictureFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

    SDL_GPUDevice* device_;
    SDL_Window* window_;
    std::string description_;
    SDL_GPUTextureFormat depthFormat_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUGraphicsPipeline* pipelineWithDepth_ = nullptr;
    SDL_GPUGraphicsPipeline* pipelineWithoutDepth_ = nullptr;
    SDL_GPUSampler* sampler_ = nullptr;        // Game textures: repeat at the edges.
    SDL_GPUSampler* pictureSampler_ = nullptr; // Full-screen pictures: clamp.

    SDL_GPUTexture* picture_ = nullptr; // The game picture being drawn.
    SDL_GPUTexture* depth_ = nullptr;   // Its depth buffer.
    Uint32 pictureScale_ = 0;

    SDL_GPUTexture* white_ = nullptr; // Used by untextured draws.
    std::map<const TextureImage*, UploadedTexture> textures_;
    SDL_GPUTexture* fullScreen_ = nullptr;
    Uint32 fullScreenWidth_ = 0;
    Uint32 fullScreenHeight_ = 0;
    std::shared_ptr<const TextureImage> fullScreenImage_;

    std::vector<GpuVertex> vertices_;
    std::vector<PreparedBatch> prepared_;
    SDL_GPUBuffer* vertexBuffer_ = nullptr;
    SDL_GPUTransferBuffer* vertexUpload_ = nullptr;
    Uint32 vertexCapacity_ = 0;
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
