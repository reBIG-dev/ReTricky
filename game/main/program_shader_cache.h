// The GPU shaders written for the game's vertex programs (see
// program_shader.h), compiled in the background while the game runs.
//
// The first time a program is drawn, its shader is queued and a worker
// thread compiles it; meanwhile the program's draws use program.vert.hlsl,
// which runs any program but more slowly. Once compiled, the shader is made
// on the window thread and from then on its draws use it.
//
// The compiled shaders are Direct3D shader model 5.1 code (see
// shader_compiler.h). A pipeline should not mix that with the shader model 6
// code of the shaders built into the program, so these vertex shaders come
// with a pixel shader of their own: screen.frag.hlsl, compiled the same way
// when the game starts. If that cannot be compiled, nothing is.

#pragma once

#include "shader_compiler.h"

#include <SDL3/SDL_gpu.h>

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace game_window {

class ProgramShaderCache {
  public:
    explicit ProgramShaderCache(SDL_GPUDevice* device);
    // Stops the worker and releases the shaders. Must happen before the
    // device is destroyed, and after the pipelines using the shaders are
    // released.
    ~ProgramShaderCache();

    ProgramShaderCache(const ProgramShaderCache&) = delete;
    ProgramShaderCache& operator=(const ProgramShaderCache&) = delete;

    // Starts the worker if shaders can be compiled on this PC. Returns false
    // (and logs why) if they cannot; the cache is then not used.
    bool start();

    // The pixel shader for pipelines with these vertex shaders. Null until
    // it is ready.
    SDL_GPUShader* fragmentShader() const {
        return fragmentShader_;
    }

    // The vertex shader written for a program, or null if it is not ready
    // (it is then queued, if it was not already) or cannot be made.
    // Window thread only.
    SDL_GPUShader* shaderFor(const std::shared_ptr<const std::vector<std::uint32_t>>& instructions);

    // Makes the GPU shaders the worker has compiled since the last call, and
    // logs them. Call once a frame, on the window thread.
    void collectFinished();

  private:
    struct Entry {
        enum class State { kQueued, kCompiled, kReady, kFailed };
        State state = State::kQueued; // Guarded by mutex_ until kReady or kFailed.
        shader_compiler::CompiledShader compiled;
        std::string error;
        double compileMilliseconds = 0;
        int instructionCount = 0;
        SDL_GPUShader* shader = nullptr; // Window thread only.
    };

    // A program whose instructions this cache has seen, by the address of
    // the instruction list the draws share. The list is held so that the
    // address cannot be reused for another program while it is here.
    struct KnownProgram {
        std::shared_ptr<const std::vector<std::uint32_t>> instructions;
        Entry* entry;
    };

    void work();
    SDL_GPUShader* makeShader(const shader_compiler::CompiledShader& compiled,
                              SDL_GPUShaderStage stage);
    void forgetUnusedPrograms();

    SDL_GPUDevice* device_;
    SDL_GPUShader* fragmentShader_ = nullptr;
    bool disabled_ = false; // Set if the pixel shader could not be made.
    std::uint64_t collections_ = 0;
    int readyCount_ = 0;
    int failedCount_ = 0;

    // Window thread only.
    std::map<const std::vector<std::uint32_t>*, KnownProgram> knownPrograms_;

    // Shared with the worker.
    std::mutex mutex_;
    std::condition_variable wake_;
    bool stopping_ = false;
    Entry fragmentEntry_;
    // One entry per different program, however many instruction lists hold
    // it (the game loads the same program again at times).
    std::map<std::vector<std::uint32_t>, std::unique_ptr<Entry>> entries_;
    std::deque<std::pair<const std::vector<std::uint32_t>*, Entry*>> queue_;
    std::vector<Entry*> finished_;
    std::thread worker_;
};

} // namespace game_window
