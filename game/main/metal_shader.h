// ReTricky's own HLSL shaders in the language of Apple's Metal.
//
// The shaders written while the game runs (program_shader.h, combiner_shader.h) are
// HLSL. Macs have a compiler for Metal's language built in, and none for HLSL. The two
// languages are close, and those shaders only use a small part of HLSL, so changing
// their text is enough. This is not a translator for any HLSL: what it knows is listed
// in metal_shader.cpp.

#pragma once

#include <string>

namespace metal_shader {

// The name of the entry point in the shaders below.
constexpr const char* kEntryPoint = "main0";

// The Metal source for one of ReTricky's HLSL shaders. It takes the same data, in the
// places where SDL's Metal driver puts it.
std::string fromHlsl(const std::string& hlsl, bool isVertexShader);

} // namespace metal_shader
