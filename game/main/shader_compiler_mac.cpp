// Compiling shaders on a Mac. See shader_compiler.h.
//
// macOS has a compiler for its own shader language, which SDL's Metal driver uses when
// it makes a shader. So here the HLSL only becomes that language (metal_shader.h).

#include "shader_compiler.h"

#include "metal_shader.h"

namespace shader_compiler {

bool available(SDL_GPUDevice* device, std::string& how) {
    if ((SDL_GetGPUShaderFormats(device) & SDL_GPU_SHADERFORMAT_MSL) == 0) {
        return false;
    }
    how = "the Metal shader compiler of macOS";
    return true;
}

bool compile(const std::string& source, SDL_GPUShaderStage stage, CompiledShader& compiled,
             std::string& /*error*/) {
    const std::string metal = metal_shader::fromHlsl(source, stage == SDL_GPU_SHADERSTAGE_VERTEX);
    compiled.format = SDL_GPU_SHADERFORMAT_MSL;
    compiled.entryPoint = metal_shader::kEntryPoint;
    compiled.code.assign(metal.begin(), metal.end());
    return true;
}

std::string compilerVersion() {
    return ""; // Nothing is worth saving: macOS keeps what it compiled itself.
}

} // namespace shader_compiler
