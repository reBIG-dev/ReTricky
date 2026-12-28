// Compiling HLSL shaders while the game runs.
//
// Used for the shaders written for each game vertex program and pixel shader
// (see program_shader_cache.h). This needs a shader compiler that is part of
// the system:
// - Windows has d3dcompiler_47.dll, which makes Direct3D shader model 5.1
//   code (DXBC) that SDL's Direct3D 12 driver takes.
// - macOS compiles Metal's language, which SDL's Metal driver takes as text.
// - Linux has none: nothing can be compiled yet, and every draw uses the
//   general shaders.
//
// shader_compiler_windows.cpp, shader_compiler_mac.cpp and
// shader_compiler_none.cpp each implement this; the build picks one.

#pragma once

#include <SDL3/SDL_gpu.h>

#include <cstdint>
#include <string>
#include <vector>

namespace shader_compiler {

struct CompiledShader {
    SDL_GPUShaderFormat format = SDL_GPU_SHADERFORMAT_INVALID;
    const char* entryPoint = "main";
    std::vector<std::uint8_t> code;
};

// True if shaders can be compiled for this GPU device. how then says what
// compiles them, for the log.
bool available(SDL_GPUDevice* device, std::string& how);

// Compiles HLSL source whose entry point is main. Returns false and fills in
// error if it could not. Can be called from any thread.
bool compile(const std::string& source, SDL_GPUShaderStage stage, CompiledShader& compiled,
             std::string& error);

// Names the compiler and the settings it compiles with. Compiled shaders
// saved on disk are only reused while this stays the same. Empty if there is
// nothing worth saving.
std::string compilerVersion();

} // namespace shader_compiler
