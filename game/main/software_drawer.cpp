// Draws frames with SDL's simple 2D renderer, without a depth buffer. Used
// only when no GPU device can be made. See frame_drawer.h.

#include "frame_drawer.h"

#include "retricky/core/log.h"

#include <SDL3/SDL.h>

#include <map>
#include <string>

namespace game_window {

namespace {

// Textures not used for this many frames are removed from the GPU.
constexpr std::uint64_t kTextureUnusedFrames = 300;

SDL_FColor toFColor(std::uint32_t argb) {
    return SDL_FColor{static_cast<float>((argb >> 16) & 0xFF) / 255.0f,
                      static_cast<float>((argb >> 8) & 0xFF) / 255.0f,
                      static_cast<float>(argb & 0xFF) / 255.0f,
                      static_cast<float>(argb >> 24) / 255.0f};
}

class SoftwareDrawer final : public FrameDrawer {
  public:
    explicit SoftwareDrawer(SDL_Renderer* renderer) : renderer_(renderer) {
        // Show at most one frame per screen refresh, like the Xbox did.
        SDL_SetRenderVSync(renderer_, 1);
        // Keep the game's 4:3 picture whatever the window size, with black bars.
        SDL_SetRenderLogicalPresentation(renderer_, kGameWidth, kGameHeight,
                                         SDL_LOGICAL_PRESENTATION_LETTERBOX);
        SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
        description_ =
            std::string("SDL renderer ") + SDL_GetRendererName(renderer_) + " (no depth buffer)";
    }

    void draw(const Frame& frame, std::uint64_t frameNumber, const char* screenshotFile) override {
        const std::uint32_t colour = frame.clearColour;
        SDL_SetRenderDrawColor(renderer_, static_cast<Uint8>(colour >> 16),
                               static_cast<Uint8>(colour >> 8), static_cast<Uint8>(colour), 255);
        SDL_RenderClear(renderer_);

        std::vector<SDL_Vertex> vertices;
        for (const Batch& batch : frame.batches) {
            if (batch.kind == Batch::Kind::kFullScreen) {
                showFullScreen(batch.settings.textures[0]);
                continue;
            }

            if (batch.kind != Batch::Kind::kTriangles) {
                continue; // No depth buffer to clear.
            }

            SDL_Texture* texture = batch.settings.textures[0]
                                       ? uploadTexture(batch.settings.textures[0], frameNumber)
                                       : nullptr;
            vertices.clear();
            for (const Vertex& vertex : batch.triangles) {
                vertices.push_back(
                    SDL_Vertex{SDL_FPoint{vertex.x, vertex.y}, toFColor(vertex.colour),
                               SDL_FPoint{vertex.texture[0].u, vertex.texture[0].v}});
            }

            SDL_RenderGeometry(renderer_, texture, vertices.data(),
                               static_cast<int>(vertices.size()), nullptr, 0);
        }

        if (screenshotFile != nullptr) {
            if (SDL_Surface* picture = SDL_RenderReadPixels(renderer_, nullptr)) {
                SDL_SavePNG(picture, screenshotFile);
                SDL_DestroySurface(picture);
            }
        }

        SDL_RenderPresent(renderer_);
        removeUnusedTextures(frameNumber);
    }

    const char* description() const override {
        return description_.c_str();
    }

  private:
    struct UploadedTexture {
        std::shared_ptr<const TextureImage> image; // Keeps the key alive.
        SDL_Texture* texture = nullptr;
        std::uint64_t lastUsedFrame = 0;
    };

    SDL_Texture* uploadTexture(const std::shared_ptr<const TextureImage>& image,
                               std::uint64_t frameNumber) {
        if (!image->compressed.empty()) {
            return nullptr; // Left over from the GPU drawer: only that can show it.
        }

        if (image->meanwhile && !image->isDecoded()) {
            return uploadTexture(image->meanwhile, frameNumber);
        }

        auto found = uploadedTextures_.find(image.get());
        if (found == uploadedTextures_.end()) {
            SDL_Texture* texture =
                SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                                  static_cast<int>(image->width), static_cast<int>(image->height));
            if (texture == nullptr) {
                return nullptr;
            }

            image->waitUntilDecoded();
            SDL_UpdateTexture(texture, nullptr, image->pixels.data(),
                              static_cast<int>(image->width * 4));
            SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
            found =
                uploadedTextures_.emplace(image.get(), UploadedTexture{image, texture, 0}).first;
        }

        found->second.lastUsedFrame = frameNumber;
        return found->second.texture;
    }

    // Full-screen pictures (video frames) change every frame, so they share
    // one texture instead of filling the texture cache.
    void showFullScreen(const std::shared_ptr<const TextureImage>& picture) {
        if (!picture) {
            return;
        }

        if (fullScreen_ == nullptr || fullScreen_->w != static_cast<int>(picture->width) ||
            fullScreen_->h != static_cast<int>(picture->height)) {
            SDL_DestroyTexture(fullScreen_);
            fullScreen_ = SDL_CreateTexture(
                renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                static_cast<int>(picture->width), static_cast<int>(picture->height));
            fullScreenImage_ = nullptr;

            if (fullScreen_ == nullptr) {
                return;
            }
        }

        if (fullScreenImage_ != picture) {
            picture->waitUntilDecoded();
            SDL_UpdateTexture(fullScreen_, nullptr, picture->pixels.data(),
                              static_cast<int>(picture->width * 4));
            fullScreenImage_ = picture;
        }

        // Drawn as a rectangle: the software renderer cannot draw triangles this large.
        SDL_RenderTexture(renderer_, fullScreen_, nullptr, nullptr);
    }

    void removeUnusedTextures(std::uint64_t frameNumber) {
        for (auto entry = uploadedTextures_.begin(); entry != uploadedTextures_.end();) {
            if (frameNumber - entry->second.lastUsedFrame > kTextureUnusedFrames) {
                SDL_DestroyTexture(entry->second.texture);
                entry = uploadedTextures_.erase(entry);
            } else {
                ++entry;
            }
        }
    }

    SDL_Renderer* renderer_;
    std::string description_;
    std::map<const TextureImage*, UploadedTexture> uploadedTextures_;
    SDL_Texture* fullScreen_ = nullptr;
    std::shared_ptr<const TextureImage> fullScreenImage_;
};

} // namespace

std::unique_ptr<FrameDrawer> createSoftwareDrawer(SDL_Window* window) {
    SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
    if (renderer == nullptr) {
        retricky::core::logError("window",
                                 std::string("Could not make a renderer: ") + SDL_GetError());
        return nullptr;
    }
    return std::make_unique<SoftwareDrawer>(renderer);
}

} // namespace game_window
