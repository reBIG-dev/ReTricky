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
// attributeFormats, if given, holds for each of the 16 inputs its number type
// and component count as (type << 8) | components, as every draw with this
// shader will have them (components 0: the attribute's fixed value). The
// shader is then smaller and quicker, both to compile and to run, but only
// right for draws with those formats. If empty, any formats work.
//
// The shader's entry point is main. Its runProgram function, which returns
// the output registers, can also be called from a test shader.
std::string hlslShaderFor(std::span<const std::uint32_t> instructionWords,
                          std::span<const std::uint32_t> attributeFormats = {});

// The inputs the program reads, one bit each (bit n for v n).
std::uint32_t inputsRead(std::span<const std::uint32_t> instructionWords);

} // namespace vertex_program
