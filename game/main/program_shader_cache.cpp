// GPU shaders written for the game's own shaders, compiled in the
// background. See program_shader_cache.h.

#include "program_shader_cache.h"

#include "combiner_shader.h"
#include "program_shader.h"
#include "shader_sources.h"

#include "retricky/core/log.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <span>
#include <utility>

namespace game_window {

namespace {

// How often (in frames) objects the game no longer uses are forgotten.
constexpr std::uint64_t kForgetInterval = 600;

double millisecondsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
        .count();
}

} // namespace

ProgramShaderCache::ProgramShaderCache(SDL_GPUDevice* device) : device_(device) {}

ProgramShaderCache::~ProgramShaderCache() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_one();
    if (worker_.joinable()) {
        worker_.join(); // Waits for a shader being compiled, if any.
    }
    for (auto& entry : entries_) {
        SDL_ReleaseGPUShader(device_, entry.second->shader);
    }
    SDL_ReleaseGPUShader(device_, screenVertexEntry_.shader);
}

bool ProgramShaderCache::start() {
    std::string how;
    if (!shader_compiler::available(device_, how)) {
        retricky::core::logInfo("window", "The game's vertex programs and pixel shaders use the "
                                          "general shaders: shaders cannot be compiled for this "
                                          "GPU interface yet");
        return false;
    }
    retricky::core::logInfo("window", "The game's vertex programs and pixel shaders get shaders "
                                      "of their own, compiled by " +
                                          how);
    screenVertexEntry_.kind = kScreenVertices;
    worker_ = std::thread(&ProgramShaderCache::work, this);
    return true;
}

SDL_GPUShader* ProgramShaderCache::vertexShaderFor(
    const std::shared_ptr<const std::vector<std::uint32_t>>& instructions) {
    if (!instructions) {
        return nullptr;
    }
    auto known = known_.find(instructions.get());
    if (known == known_.end()) {
        std::vector<std::uint32_t> key{kVertexProgram};
        key.insert(key.end(), instructions->begin(), instructions->end());
        remember(instructions, std::move(key));
        known = known_.find(instructions.get());
    }
    return known->second.entry->shader;
}

SDL_GPUShader*
ProgramShaderCache::pixelShaderFor(const std::shared_ptr<const PixelShader>& pixelShader) {
    if (!pixelShader) {
        if (noPixelShaderEntry_ == nullptr) {
            noPixelShaderEntry_ = findOrQueue({kPixelShader});
        }
        return noPixelShaderEntry_->shader;
    }
    auto known = known_.find(pixelShader.get());
    if (known == known_.end()) {
        // The constant colours are left out of the key: they reach the
        // shader as uniforms.
        std::vector<std::uint32_t> key{kPixelShader};
        for (std::size_t word = 0; word < pixelShader->definition.size(); ++word) {
            key.push_back(combiner_shader::isConstantWord(word) ? 0
                                                                : pixelShader->definition[word]);
        }
        remember(pixelShader, std::move(key));
        known = known_.find(pixelShader.get());
    }
    return known->second.entry->shader;
}

void ProgramShaderCache::remember(std::shared_ptr<const void> object,
                                  std::vector<std::uint32_t> key) {
    Entry* entry = findOrQueue(std::move(key));
    const void* address = object.get();
    known_.emplace(address, Known{std::move(object), entry});
}

ProgramShaderCache::Entry* ProgramShaderCache::findOrQueue(std::vector<std::uint32_t> key) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto found = entries_.find(key);
    if (found == entries_.end()) {
        auto entry = std::make_unique<Entry>();
        entry->kind = static_cast<Kind>(key[0]);
        found = entries_.emplace(std::move(key), std::move(entry)).first;
        // The key stays where it is in the map, so the worker can read it.
        queue_.emplace_back(&found->first, found->second.get());
        wake_.notify_one();
    }
    return found->second.get();
}

void ProgramShaderCache::collectFinished() {
    if (++collections_ % kForgetInterval == 0) {
        forgetUnused();
    }
    std::vector<Entry*> finished;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        finished.swap(finished_);
    }
    for (Entry* entry : finished) {
        // The worker is done with the entry, so no lock is needed from here.
        if (entry->state == Entry::State::kCompiled) {
            const SDL_GPUShaderStage stage = entry->kind == kPixelShader
                                                 ? SDL_GPU_SHADERSTAGE_FRAGMENT
                                                 : SDL_GPU_SHADERSTAGE_VERTEX;
            entry->shader = makeShader(entry->compiled, stage, entry->kind);
            if (entry->shader == nullptr) {
                entry->error = std::string("the GPU did not take it: ") + SDL_GetError();
            }
        }
        entry->state = entry->shader != nullptr ? Entry::State::kReady : Entry::State::kFailed;
        entry->compiled.code = {};
        logFinished(*entry);
    }
}

void ProgramShaderCache::logFinished(const Entry& entry) {
    std::string what;
    if (entry.kind == kVertexProgram) {
        what = "vertex program, " + std::to_string(entry.size) + " instructions";
    } else if (entry.kind == kPixelShader) {
        what = "pixel shader, " + std::to_string(entry.size) + " combiner stages";
    } else {
        what = "ready-made vertices";
    }
    char time[64];
    std::snprintf(time, sizeof(time), "compiled in %.0f ms", entry.compileMilliseconds);
    if (entry.state == Entry::State::kReady) {
        ++readyCount_;
        retricky::core::logInfo("window", "Shader " + std::to_string(readyCount_) + " ready (" +
                                              what + ", " + time + ")");
        return;
    }
    // Its draws keep the general shaders. The first failure is shown in
    // full; it is most likely the same for the rest.
    ++failedCount_;
    const std::string text = "A shader (" + what +
                             ") could not be made, so its draws keep the "
                             "general shaders: " +
                             entry.error;
    if (failedCount_ == 1) {
        retricky::core::logWarning("window", text);
    } else {
        retricky::core::logDebug("window", text);
    }
}

void ProgramShaderCache::work() {
    // The shader for ready-made vertices first: it is small, and most
    // screens use it.
    compile({kScreenVertices}, screenVertexEntry_);

    for (;;) {
        const std::vector<std::uint32_t>* key = nullptr;
        Entry* entry = nullptr;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (stopping_) {
                return;
            }
            key = queue_.front().first;
            entry = queue_.front().second;
            queue_.pop_front();
        }
        compile(*key, *entry);
    }
}

void ProgramShaderCache::compile(const std::vector<std::uint32_t>& key, Entry& entry) {
    const auto start = std::chrono::steady_clock::now();
    const std::span<const std::uint32_t> words = std::span<const std::uint32_t>(key).subspan(1);
    std::string source;
    std::size_t size = 0;
    SDL_GPUShaderStage stage = SDL_GPU_SHADERSTAGE_VERTEX;
    if (key[0] == kVertexProgram) {
        source = vertex_program::hlslShaderFor(words);
        size = words.size() / 4;
    } else if (key[0] == kPixelShader) {
        source = combiner_shader::hlslShaderFor(words);
        stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
        if (words.size() >= combiner_shader::kDefinitionWords) {
            size = std::min<std::size_t>(words[53] & 0xFF, 8); // The stage count.
        }
    } else {
        source.assign(reinterpret_cast<const char*>(screen_vert_hlsl), sizeof(screen_vert_hlsl));
    }

    shader_compiler::CompiledShader compiled;
    std::string error;
    bool compiledOk = false;
    if (source.empty()) {
        error = "the vertex program changes constants, which only the general shader can do";
    } else {
        compiledOk = shader_compiler::compile(source, stage, compiled, error);
    }

    std::lock_guard<std::mutex> lock(mutex_);
    entry.compiled = std::move(compiled);
    entry.error = std::move(error);
    entry.compileMilliseconds = millisecondsSince(start);
    entry.size = size;
    entry.state = compiledOk ? Entry::State::kCompiled : Entry::State::kFailed;
    finished_.push_back(&entry);
}

SDL_GPUShader* ProgramShaderCache::makeShader(const shader_compiler::CompiledShader& compiled,
                                              SDL_GPUShaderStage stage, Kind kind) {
    SDL_GPUShaderCreateInfo info{};
    info.code = compiled.code.data();
    info.code_size = compiled.code.size();
    info.entrypoint = "main";
    info.format = compiled.format;
    info.stage = stage;
    info.num_uniform_buffers = 1;
    if (kind == kVertexProgram) {
        info.num_storage_buffers = 1; // The frame data.
    } else if (kind == kPixelShader) {
        info.num_samplers = kTextureStages;
    }
    return SDL_CreateGPUShader(device_, &info);
}

void ProgramShaderCache::forgetUnused() {
    for (auto known = known_.begin(); known != known_.end();) {
        // Only this cache still holds it: no draw can name it again.
        if (known->second.object.use_count() == 1) {
            known = known_.erase(known);
        } else {
            ++known;
        }
    }
}

} // namespace game_window
