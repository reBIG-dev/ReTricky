// GPU shaders written for one game vertex program each.
//
// program.vert.hlsl runs any of the game's vertex programs by stepping
// through its instructions for every vertex, which is slow on a GPU. The
// game only has a few dozen programs, so ReTricky instead writes a shader for
// each program as it is first used: the program's instructions become plain
// HLSL statements, one after another, which the GPU runs many times faster.
// See docs/graphics/3d-drawing.md.

#pragma once

#include <cstdint>
#include <span>
#include <string>

namespace vertex_program {

// HLSL source for a vertex shader that runs the program whose instructions
// are given (four words each, as Program::instructionWords() holds them). It
// takes the same data and uniforms as program.vert.hlsl and gives the same
// results. Empty if the program writes constants (the GPU cannot run those).
//
// The shader's entry point is main. Its runProgram function, which returns
// the output registers, can also be called from a test shader.
std::string hlslShaderFor(std::span<const std::uint32_t> instructionWords);

} // namespace vertex_program
