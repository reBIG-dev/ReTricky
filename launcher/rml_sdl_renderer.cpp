#include "rml_sdl_renderer.h"

#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/FileInterface.h>

#include <cstddef>
#include <cstdint>
#include <memory>

namespace retricky::launcher {

RmlSdlRenderer::RmlSdlRenderer(SDL_Renderer* renderer)
    : renderer_(renderer),
      premultipliedBlend_(SDL_ComposeCustomBlendMode(
          SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD,
          SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD)) {}

void RmlSdlRenderer::beginFrame() {
    SDL_SetRenderDrawBlendMode(renderer_, premultipliedBlend_);
    scissorOn_ = false;
    SDL_SetRenderClipRect(renderer_, nullptr);
}

void RmlSdlRenderer::endFrame() {
    SDL_SetRenderClipRect(renderer_, nullptr);
}

Rml::CompiledGeometryHandle RmlSdlRenderer::CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                            Rml::Span<const int> indices) {
    auto geometry = std::make_unique<Geometry>();
    geometry->vertices.reserve(vertices.size());
    for (const Rml::Vertex& vertex : vertices) {
        SDL_Vertex out;
        out.position = {vertex.position.x, vertex.position.y};
        out.color = {vertex.colour.red / 255.0f, vertex.colour.green / 255.0f,
                     vertex.colour.blue / 255.0f, vertex.colour.alpha / 255.0f};
        out.tex_coord = {vertex.tex_coord.x, vertex.tex_coord.y};
        geometry->vertices.push_back(out);
    }
    geometry->indices.assign(indices.begin(), indices.end());
    return reinterpret_cast<Rml::CompiledGeometryHandle>(geometry.release());
}

void RmlSdlRenderer::RenderGeometry(Rml::CompiledGeometryHandle handle, Rml::Vector2f translation,
                                    Rml::TextureHandle texture) {
    const Geometry& geometry = *reinterpret_cast<const Geometry*>(handle);
    moved_ = geometry.vertices;
    for (SDL_Vertex& vertex : moved_) {
        vertex.position.x += translation.x;
        vertex.position.y += translation.y;
    }
    SDL_RenderGeometry(renderer_, reinterpret_cast<SDL_Texture*>(texture), moved_.data(),
                       static_cast<int>(moved_.size()), geometry.indices.data(),
                       static_cast<int>(geometry.indices.size()));
}

void RmlSdlRenderer::ReleaseGeometry(Rml::CompiledGeometryHandle handle) {
    delete reinterpret_cast<Geometry*>(handle);
}

Rml::TextureHandle RmlSdlRenderer::LoadTexture(Rml::Vector2i& size, const Rml::String& source) {
    // Read through RmlUi's file interface, so paths work the same as for the
    // screens' own files.
    Rml::FileInterface* files = Rml::GetFileInterface();
    const Rml::FileHandle file = files->Open(source);
    if (!file) {
        Rml::Log::Message(Rml::Log::LT_WARNING, "Could not open the picture %s", source.c_str());
        return {};
    }
    const std::size_t length = files->Length(file);
    std::vector<Rml::byte> bytes(length);
    files->Read(bytes.data(), length, file);
    files->Close(file);

    // SDL reads BMP and PNG pictures.
    SDL_Surface* loaded = SDL_LoadSurface_IO(SDL_IOFromConstMem(bytes.data(), length), true);
    if (!loaded) {
        Rml::Log::Message(Rml::Log::LT_WARNING, "Could not read the picture %s: %s", source.c_str(),
                          SDL_GetError());
        return {};
    }
    SDL_Surface* rgba = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(loaded);
    if (!rgba) {
        return {};
    }

    // Multiply each colour by its alpha, as RmlUi's own textures are.
    const auto width = static_cast<std::size_t>(rgba->w);
    std::vector<Rml::byte> pixels(width * static_cast<std::size_t>(rgba->h) * 4);
    for (int y = 0; y < rgba->h; ++y) {
        const auto* row = static_cast<const std::uint8_t*>(rgba->pixels) + y * rgba->pitch;
        Rml::byte* out = pixels.data() + static_cast<std::size_t>(y) * width * 4;
        for (int x = 0; x < rgba->w; ++x) {
            const std::uint8_t* pixel = row + x * 4;
            const unsigned alpha = pixel[3];
            out[x * 4 + 0] = static_cast<Rml::byte>(pixel[0] * alpha / 255);
            out[x * 4 + 1] = static_cast<Rml::byte>(pixel[1] * alpha / 255);
            out[x * 4 + 2] = static_cast<Rml::byte>(pixel[2] * alpha / 255);
            out[x * 4 + 3] = static_cast<Rml::byte>(alpha);
        }
    }
    size = {rgba->w, rgba->h};
    SDL_DestroySurface(rgba);
    return reinterpret_cast<Rml::TextureHandle>(textureFromPixels(pixels.data(), size));
}

Rml::TextureHandle RmlSdlRenderer::GenerateTexture(Rml::Span<const Rml::byte> pixels,
                                                   Rml::Vector2i size) {
    return reinterpret_cast<Rml::TextureHandle>(textureFromPixels(pixels.data(), size));
}

SDL_Texture* RmlSdlRenderer::textureFromPixels(const Rml::byte* pixels, Rml::Vector2i size) {
    SDL_Texture* texture = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_STATIC, size.x, size.y);
    if (!texture) {
        return nullptr;
    }
    SDL_UpdateTexture(texture, nullptr, pixels, size.x * 4);
    SDL_SetTextureBlendMode(texture, premultipliedBlend_);
    return texture;
}

void RmlSdlRenderer::ReleaseTexture(Rml::TextureHandle texture) {
    SDL_DestroyTexture(reinterpret_cast<SDL_Texture*>(texture));
}

void RmlSdlRenderer::EnableScissorRegion(bool enable) {
    scissorOn_ = enable;
    SDL_SetRenderClipRect(renderer_, enable ? &scissor_ : nullptr);
}

void RmlSdlRenderer::SetScissorRegion(Rml::Rectanglei region) {
    scissor_ = {region.Left(), region.Top(), region.Width(), region.Height()};
    if (scissorOn_) {
        SDL_SetRenderClipRect(renderer_, &scissor_);
    }
}

} // namespace retricky::launcher
