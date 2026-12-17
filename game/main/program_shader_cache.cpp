// The GPU shaders written for the game's vertex programs, compiled in the
// background. See program_shader_cache.h.

#include "program_shader_cache.h"

#include "game_window.h"
#include "program_shader.h"
#include "shader_sources.h"

#include "retricky/core/log.h"

#include <chrono>
#include <cstdio>
#include <span>
#include <utility>

namespace game_window {

namespace {

// How often (in frames) programs the game no longer uses are forgotten.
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
    SDL_ReleaseGPUShader(device_, fragmentShader_);
}

bool ProgramShaderCache::start() {
    std::string how;
    if (!shader_compiler::available(device_, how)) {
        retricky::core::logInfo("window", "The game's vertex programs all run in one general "
                                          "shader: shaders cannot be compiled for this GPU "
                                          "interface yet");
        return false;
    }
    retricky::core::logInfo(
        "window", "The game's vertex programs get shaders of their own, compiled by " + how);
    worker_ = std::thread(&ProgramShaderCache::work, this);
    return true;
}

SDL_GPUShader* ProgramShaderCache::shaderFor(
    const std::shared_ptr<const std::vector<std::uint32_t>>& instructions) {
    if (disabled_ || !instructions) {
        return nullptr;
    }
    auto known = knownPrograms_.find(instructions.get());
    if (known == knownPrograms_.end()) {
        Entry* entry = nullptr;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto found = entries_.find(*instructions);
            if (found == entries_.end()) {
                found = entries_.emplace(*instructions, std::make_unique<Entry>()).first;
                // The key stays where it is in the map, so the worker can
                // read the instructions from it.
                queue_.emplace_back(&found->first, found->second.get());
                wake_.notify_one();
            }
            entry = found->second.get();
        }
        known = knownPrograms_.emplace(instructions.get(), KnownProgram{instructions, entry}).first;
    }
    if (fragmentShader_ == nullptr) {
        return nullptr;
    }
    return known->second.entry->shader;
}

void ProgramShaderCache::collectFinished() {
    if (++collections_ % kForgetInterval == 0) {
        forgetUnusedPrograms();
    }
    std::vector<Entry*> finished;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        finished.swap(finished_);
    }
    for (Entry* entry : finished) {
        // The worker is done with the entry, so no lock is needed from here.
        if (entry->state == Entry::State::kCompiled) {
            const SDL_GPUShaderStage stage = entry == &fragmentEntry_ ? SDL_GPU_SHADERSTAGE_FRAGMENT
                                                                      : SDL_GPU_SHADERSTAGE_VERTEX;
            entry->shader = makeShader(entry->compiled, stage);
            if (entry->shader == nullptr) {
                entry->error = std::string("the GPU did not take it: ") + SDL_GetError();
            }
        }
        entry->state = entry->shader != nullptr ? Entry::State::kReady : Entry::State::kFailed;
        entry->compiled.code = {};

        char text[200];
        if (entry == &fragmentEntry_) {
            if (entry->shader == nullptr) {
                retricky::core::logWarning(
                    "window", "The pixel shader for the vertex programs' own shaders could not "
                              "be made, so the programs keep the general shader: " +
                                  entry->error);
                disabled_ = true;
                std::lock_guard<std::mutex> lock(mutex_);
                stopping_ = true;
                wake_.notify_one();
            } else {
                fragmentShader_ = entry->shader;
                entry->shader = nullptr; // Released as fragmentShader_.
                std::snprintf(text, sizeof(text),
                              "Pixel shader for the vertex programs compiled in %.0f ms",
                              entry->compileMilliseconds);
                retricky::core::logInfo("window", text);
            }
        } else if (entry->state == Entry::State::kReady) {
            ++readyCount_;
            std::snprintf(text, sizeof(text),
                          "Vertex program shader %d ready (%d instructions, compiled in %.0f ms)",
                          readyCount_, entry->instructionCount, entry->compileMilliseconds);
            retricky::core::logInfo("window", text);
        } else {
            // Its draws keep the general shader. The first failure is shown
            // in full; it is most likely the same for the rest.
            ++failedCount_;
            std::snprintf(text, sizeof(text),
                          "Vertex program shader %d (%d instructions) could not be made, so "
                          "the program keeps the general shader: ",
                          failedCount_, entry->instructionCount);
            if (failedCount_ == 1) {
                retricky::core::logWarning("window", text + entry->error);
            } else {
                retricky::core::logDebug("window", text + entry->error);
            }
        }
    }
}

void ProgramShaderCache::work() {
    // The pixel shader first: without it no vertex shader is used.
    {
        const std::string source(reinterpret_cast<const char*>(screen_frag_hlsl),
                                 sizeof(screen_frag_hlsl));
        const auto start = std::chrono::steady_clock::now();
        shader_compiler::CompiledShader compiled;
        std::string error;
        const bool compiledOk =
            shader_compiler::compile(source, SDL_GPU_SHADERSTAGE_FRAGMENT, compiled, error);
        std::lock_guard<std::mutex> lock(mutex_);
        fragmentEntry_.compiled = std::move(compiled);
        fragmentEntry_.error = std::move(error);
        fragmentEntry_.compileMilliseconds = millisecondsSince(start);
        fragmentEntry_.state = compiledOk ? Entry::State::kCompiled : Entry::State::kFailed;
        finished_.push_back(&fragmentEntry_);
        if (!compiledOk) {
            return;
        }
    }

    for (;;) {
        const std::vector<std::uint32_t>* instructions = nullptr;
        Entry* entry = nullptr;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (stopping_) {
                return;
            }
            instructions = queue_.front().first;
            entry = queue_.front().second;
            queue_.pop_front();
        }

        const auto start = std::chrono::steady_clock::now();
        shader_compiler::CompiledShader compiled;
        std::string error;
        bool compiledOk = false;
        const std::string source =
            vertex_program::hlslShaderFor(std::span<const std::uint32_t>(*instructions));
        if (source.empty()) {
            error = "it changes constants, which only the general shader can do";
        } else {
            compiledOk =
                shader_compiler::compile(source, SDL_GPU_SHADERSTAGE_VERTEX, compiled, error);
        }

        std::lock_guard<std::mutex> lock(mutex_);
        entry->compiled = std::move(compiled);
        entry->error = std::move(error);
        entry->compileMilliseconds = millisecondsSince(start);
        entry->instructionCount = static_cast<int>(instructions->size() / 4);
        entry->state = compiledOk ? Entry::State::kCompiled : Entry::State::kFailed;
        finished_.push_back(entry);
    }
}

SDL_GPUShader* ProgramShaderCache::makeShader(const shader_compiler::CompiledShader& compiled,
                                              SDL_GPUShaderStage stage) {
    SDL_GPUShaderCreateInfo info{};
    info.code = compiled.code.data();
    info.code_size = compiled.code.size();
    info.entrypoint = "main";
    info.format = compiled.format;
    info.stage = stage;
    info.num_uniform_buffers = 1;
    if (stage == SDL_GPU_SHADERSTAGE_VERTEX) {
        info.num_storage_buffers = 1; // The frame data.
    } else {
        info.num_samplers = kTextureStages;
    }
    return SDL_CreateGPUShader(device_, &info);
}

void ProgramShaderCache::forgetUnusedPrograms() {
    for (auto known = knownPrograms_.begin(); known != knownPrograms_.end();) {
        // Only this cache still holds the list: no draw can name it again.
        if (known->second.instructions.use_count() == 1) {
            known = knownPrograms_.erase(known);
        } else {
            ++known;
        }
    }
}

} // namespace game_window
