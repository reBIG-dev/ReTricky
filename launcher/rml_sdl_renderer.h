// Draws RmlUi's screens with SDL's 2D renderer.
//
// RmlUi hands over triangles with colours and textures; this turns them into
// SDL_RenderGeometry calls. Only what the launcher's screens use is supported:
// no transforms, clip masks, layers, filters or gradients.
#pragma once

#include "retricky/input/button_icons.h"

#include <RmlUi/Core/RenderInterface.h>

#include <SDL3/SDL.h>

#include <filesystem>
#include <vector>

namespace retricky::launcher {

class RmlSdlRenderer : public Rml::RenderInterface {
  public:
    // icons: shown for pictures named "icon:<profile>/<name>", such as
    // "icon:ps2/left_trigger".
    // userData: the folder that those named "title:<name>" are found from, the player's own
    // title pictures (settings/players_files.h). They can be very large, so they are made
    // smaller, and see-through edges are left out.
    // mods: the folder of those named "mod:<file>", such as "mod:maps/one/preview.png". Anyone
    // can have made them, and they are made small.
    // communityPictures: the folder of those named "community:<file>", from the web
    // (community_feed.h). They can be JPEGs too, and are made smaller.
    RmlSdlRenderer(SDL_Renderer* renderer, input::ButtonIcons& icons,
                   std::filesystem::path userData, std::filesystem::path mods,
                   std::filesystem::path communityPictures, std::filesystem::path playerPicture);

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

    // A copy of the picture a source names; null, with a message, if there is none.
    SDL_Surface* loadPicture(const Rml::String& source);
    SDL_Texture* textureFromPixels(const Rml::byte* pixels, Rml::Vector2i size);

    SDL_Renderer* renderer_;
    input::ButtonIcons& icons_;
    std::filesystem::path userData_;
    std::filesystem::path mods_;
    std::filesystem::path communityPictures_;
    std::filesystem::path playerPicture_;
    // RmlUi's colours have their alpha already multiplied in.
    SDL_BlendMode premultipliedBlend_;
    std::vector<SDL_Vertex> moved_; // Vertices of the draw being made, moved into place.
    SDL_Rect scissor_ = {};
    bool scissorOn_ = false;
};

} // namespace retricky::launcher
