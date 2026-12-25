// GPU pixel shaders written for one game pixel shader each.
//
// The game's pixel shaders are settings for the Xbox graphics chip's register
// combiners (see game/shaders/screen.frag.hlsl, which carries out any of
// them). That shader decides at every pixel which registers each stage reads
// and writes, which is a lot of work per pixel, and the game draws more than a
// million pixels a frame at 2x size. So, like the vertex programs (see
// program_shader.h), each pixel shader the game uses gets a shader written for
// it: its settings become plain HLSL statements, and the GPU only does the
// sums. See docs/graphics/3d-drawing.md.

#pragma once

#include <cstdint>
#include <span>
#include <string>

namespace combiner_shader {

// The number of words in a pixel shader's settings (D3DPIXELSHADERDEF).
constexpr std::size_t kDefinitionWords = 60;

// True for the words that are constant colours. Those reach the shader as
// uniforms, so pixel shaders that differ only in them share a shader.
bool isConstantWord(std::size_t word);

// HLSL source for a pixel shader carrying out these settings (all 60 words),
// or, if definition is empty, what the chip does with no pixel shader set
// (texture 0 times the diffuse colour). It takes the same textures and
// uniforms as screen.frag.hlsl and gives the same results. Its entry point is
// main.
// alphaTest: whether the draws use the alpha test. A shader that can throw
// pixels away keeps the graphics card from skipping hidden ones early, so
// draws without the test get one that cannot.
std::string hlslShaderFor(std::span<const std::uint32_t> definition, bool alphaTest);

} // namespace combiner_shader
