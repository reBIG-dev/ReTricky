// GPU shaders written for the game's own shaders, compiled in the background
// while the game runs: one for each vertex program (see program_shader.h) and
// one for each pixel shader (see combiner_shader.h).
//
// The first time a vertex program or pixel shader is drawn, its shader is
// queued and worker threads compile it; meanwhile its draws use the general
// shaders built into ReTricky (program.vert.hlsl and screen.frag.hlsl), which
// carry out any of them but more slowly. Once compiled, the shader is made on
// the window thread, and draws whose shaders are both ready use them.
//
// Compiled shaders are also saved in a folder (user-data/shader-cache), so
// that the next time the game runs they are ready at once instead of being
// compiled again.
//
// The compiled shaders are Direct3D shader model 5.1 code (see
// shader_compiler.h). A pipeline should not mix that with the shader model 6
// code of the shaders built into ReTricky, so draws of ready-made vertices
// (screen.vert.hlsl) get a copy of that shader compiled the same way when the
// game starts.

#pragma once

#include "game_window.h"
#include "shader_compiler.h"

#include <SDL3/SDL_gpu.h>

#include <array>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace game_window {

class ProgramShaderCache {
  public:
    // Compiled shaders are saved in, and read back from, saveFolder; an empty
    // path saves none.
    ProgramShaderCache(SDL_GPUDevice* device, std::filesystem::path saveFolder);
    // Stops the workers and releases the shaders. Must happen before the
    // device is destroyed, and after the pipelines using the shaders are
    // released.
    ~ProgramShaderCache();

    ProgramShaderCache(const ProgramShaderCache&) = delete;
    ProgramShaderCache& operator=(const ProgramShaderCache&) = delete;

    // Starts the workers if shaders can be compiled on this PC. Returns false
    // (and logs why) if they cannot; the cache is then not used.
    bool start();

    // Each of these returns the shader, or null if it is not ready (it is
    // then queued, if it was not already) or cannot be made. Window thread
    // only.

    // The vertex shader written for a vertex program, reading its inputs in
    // the formats the draw's attributes give.
    SDL_GPUShader*
    vertexShaderFor(const std::shared_ptr<const std::vector<std::uint32_t>>& instructions,
                    const std::array<ProgramDraw::Attribute, 16>& attributes);
    // The pixel shader written for a game pixel shader, or for none (null),
    // with or without the alpha test.
    SDL_GPUShader* pixelShaderFor(const std::shared_ptr<const PixelShader>& pixelShader,
                                  bool alphaTest);
    // The vertex shader for ready-made vertices (screen.vert.hlsl).
    SDL_GPUShader* screenVertexShader() const {
        return screenVertexEntry_.shader;
    }

    // Makes the GPU shaders the workers have compiled since the last call, and
    // logs them. Call once a frame, on the window thread.
    void collectFinished();

  private:
    // What a shader is written for: the first word of each entry's key. The
    // rest of the key is, for a vertex program, the format of each of its 16
    // inputs and then its instructions; for a pixel shader, 1 if it does the
    // alpha test (else 0) and then its settings.
    enum Kind : std::uint32_t { kVertexProgram = 1, kPixelShader = 2, kScreenVertices = 3 };

    struct Entry {
        enum class State { kQueued, kCompiled, kReady, kFailed };
        State state = State::kQueued; // Guarded by mutex_ until kReady or kFailed.
        Kind kind = kVertexProgram;
        shader_compiler::CompiledShader compiled;
        std::string error;
        bool fromDisk = false; // Read from saveFolder_, not compiled.
        double compileMilliseconds = 0;
        std::size_t size = 0;            // Instructions or combiner stages, for the log.
        SDL_GPUShader* shader = nullptr; // Window thread only.
    };

    // An instruction list or pixel shader this cache has seen, by the
    // address the draws share and, for a vertex program, the formats of its
    // inputs (for a pixel shader, whether it does the alpha test). The object is held so that the
    // address cannot be reused for another one while it is here.
    using KnownKey = std::pair<const void*, std::array<std::uint32_t, 16>>;
    struct Known {
        std::shared_ptr<const void> object;
        Entry* entry;
    };

    Entry* findOrQueue(std::vector<std::uint32_t> key);
    Entry* remember(const KnownKey& knownKey, std::shared_ptr<const void> object,
                    std::vector<std::uint32_t> key);
    void work();
    void compile(const std::vector<std::uint32_t>& key, Entry& entry);
    std::filesystem::path savedFileFor(const std::string& source, SDL_GPUShaderStage stage) const;
    bool readSaved(const std::filesystem::path& file,
                   shader_compiler::CompiledShader& compiled) const;
    void save(const std::filesystem::path& file,
              const shader_compiler::CompiledShader& compiled) const;
    SDL_GPUShader* makeShader(const shader_compiler::CompiledShader& compiled,
                              SDL_GPUShaderStage stage, Kind kind);
    void logFinished(const Entry& entry);
    void forgetUnused();

    SDL_GPUDevice* device_;
    std::filesystem::path saveFolder_;
    std::string compilerVersion_;
    std::uint64_t collections_ = 0;
    int readyCount_ = 0;
    int failedCount_ = 0;
    int unloggedFromDisk_ = 0;

    // Window thread only.
    std::map<KnownKey, Known> known_;
    Entry* noPixelShaderEntries_[2] = {}; // Without and with the alpha test.

    // Shared with the workers.
    std::mutex mutex_;
    std::condition_variable wake_;
    bool stopping_ = false;
    const std::vector<std::uint32_t> screenVertexKey_{kScreenVertices};
    Entry screenVertexEntry_;
    // One entry per different key, however many objects have it (the game
    // loads the same program again at times, and pixel shaders that differ
    // only in their constant colours share one).
    std::map<std::vector<std::uint32_t>, std::unique_ptr<Entry>> entries_;
    std::deque<std::pair<const std::vector<std::uint32_t>*, Entry*>> queue_;
    std::vector<Entry*> finished_;
    std::vector<std::thread> workers_;
};

} // namespace game_window
