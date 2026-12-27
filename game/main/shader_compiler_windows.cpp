// Compiling shaders with the compiler that is part of Windows
// (d3dcompiler_47.dll). See shader_compiler.h.
//
// The DLL is loaded when first needed rather than linked, so ReTricky still
// starts if it is missing; the vertex programs then share one shader.

#include "shader_compiler.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <d3dcompiler.h>

#include <cstring>
#include <mutex>

namespace shader_compiler {

namespace {

// D3DCompile from d3dcompiler_47.dll, or null if it could not be loaded.
pD3DCompile compileFunction() {
    static pD3DCompile function = nullptr;
    static std::once_flag loadOnce;
    std::call_once(loadOnce, [] {
        HMODULE library = LoadLibraryW(L"d3dcompiler_47.dll");
        if (library != nullptr) {
            function = reinterpret_cast<pD3DCompile>(
                reinterpret_cast<void*>(GetProcAddress(library, "D3DCompile")));
        }
    });
    return function;
}

std::string blobText(ID3DBlob* blob) {
    if (blob == nullptr) {
        return {};
    }
    const char* text = static_cast<const char*>(blob->GetBufferPointer());
    return std::string(text, strnlen(text, blob->GetBufferSize()));
}

} // namespace

bool available(SDL_GPUDevice* device, std::string& how) {
    // Shader model 5.1 code is what SDL's Direct3D 12 driver calls DXBC.
    if ((SDL_GetGPUShaderFormats(device) & SDL_GPU_SHADERFORMAT_DXBC) == 0 ||
        compileFunction() == nullptr) {
        return false;
    }
    how = "the Windows shader compiler (d3dcompiler_47.dll)";
    return true;
}

bool compile(const std::string& source, SDL_GPUShaderStage stage, CompiledShader& compiled,
             std::string& error) {
    const pD3DCompile d3dCompile = compileFunction();
    if (d3dCompile == nullptr) {
        error = "d3dcompiler_47.dll could not be loaded";
        return false;
    }

    const char* target = stage == SDL_GPU_SHADERSTAGE_VERTEX ? "vs_5_1" : "ps_5_1";
    ID3DBlob* code = nullptr;
    ID3DBlob* messages = nullptr;

    // Light optimisation: the GPU driver optimises the code again anyway, and
    // the highest level took seconds per shader.
    const HRESULT result =
        d3dCompile(source.data(), source.size(), "retricky", nullptr, nullptr, "main", target,
                   D3DCOMPILE_OPTIMIZATION_LEVEL1, 0, &code, &messages);
    if (FAILED(result) || code == nullptr) {
        error = blobText(messages);

        if (error.empty()) {
            error = "D3DCompile failed with error " + std::to_string(static_cast<long>(result));
        }

        if (code != nullptr) {
            code->Release();
        }

        if (messages != nullptr) {
            messages->Release();
        }

        return false;
    }

    const auto* bytes = static_cast<const std::uint8_t*>(code->GetBufferPointer());
    compiled.format = SDL_GPU_SHADERFORMAT_DXBC;
    compiled.code.assign(bytes, bytes + code->GetBufferSize());
    code->Release();
    if (messages != nullptr) {
        messages->Release(); // Warnings only.
    }

    return true;
}

std::string compilerVersion() {
    return "d3dcompiler_47, shader model 5.1, optimisation level 1";
}

} // namespace shader_compiler
