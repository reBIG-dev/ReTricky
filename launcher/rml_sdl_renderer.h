// Draws RmlUi's screens with SDL's 2D renderer.
//
// RmlUi hands over triangles with colours and textures; this turns them into
// SDL_RenderGeometry calls. Only what the launcher's screens use is supported:
// no transforms, clip masks, layers, filters or gradients.
#pragma once

#include <RmlUi/Core/RenderInterface.h>

#include <SDL3/SDL.h>

#include <vector>

namespace retricky::launcher {

class RmlSdlRenderer : public Rml::RenderInterface {
  public:
    explicit RmlSdlRenderer(SDL_Renderer* renderer);

    // Called before and after RmlUi draws a frame.
    void beginFrame();
    void endFrame();

    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                Rml::Span<const int> indices) override;
    void RenderGeometry(Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation,
                        Rml::TextureHandle texture) override;
    void ReleaseGeometry(Rml::CompiledGeometryHandle geometry) override;

    Rml::TextureHandle LoadTexture(Rml::Vector2i& size, const Rml::String& source) override;
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> pixels,
                                       Rml::Vector2i size) override;
    void ReleaseTexture(Rml::TextureHandle texture) override;

    void EnableScissorRegion(bool enable) override;
    void SetScissorRegion(Rml::Rectanglei region) override;

  private:
    // Triangles kept for drawing, in SDL's own form.
    struct Geometry {
        std::vector<SDL_Vertex> vertices;
        std::vector<int> indices;
    };

    SDL_Texture* textureFromPixels(const Rml::byte* pixels, Rml::Vector2i size);

    SDL_Renderer* renderer_;
    // RmlUi's colours have their alpha already multiplied in.
    SDL_BlendMode premultipliedBlend_;
    std::vector<SDL_Vertex> moved_; // Vertices of the draw being made, moved into place.
    SDL_Rect scissor_ = {};
    bool scissorOn_ = false;
};

} // namespace retricky::launcher
