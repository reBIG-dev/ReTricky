// No shader compiler on this system: see shader_compiler.h.

#include "shader_compiler.h"

namespace shader_compiler {

bool available(SDL_GPUDevice* /*device*/, std::string& /*how*/) {
    return false;
}

bool compile(const std::string& /*source*/, SDL_GPUShaderStage /*stage*/,
             CompiledShader& /*compiled*/, std::string& error) {
    error = "No shader compiler on this system";
    return false;
}

std::string compilerVersion() {
    return "none";
}

} // namespace shader_compiler
