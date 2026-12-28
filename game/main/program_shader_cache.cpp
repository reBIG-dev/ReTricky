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
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <span>
#include <system_error>
#include <utility>

namespace game_window {

namespace {

// How often (in frames) objects the game no longer uses are forgotten.
constexpr std::uint64_t kForgetInterval = 600;

// The most worker threads compiling at once. Compiling is slow (a second or
// more for a long vertex program), so several help when the game starts
// using many new programs together, but the game itself needs the processor
// too.
constexpr unsigned kMostWorkers = 4;

// The start of a saved shader file. The shader's format (one 32-bit word)
// and its code follow.
constexpr char kSavedMagic[4] = {'R', 'T', 'S', 'C'};

// 64-bit FNV-1a hash.
std::uint64_t hashOf(const std::string& text, std::uint64_t hash = 14695981039346656037ull) {
    for (const char character : text) {
        hash ^= static_cast<unsigned char>(character);
        hash *= 1099511628211ull;
    }
    return hash;
}

// The word saying how a vertex program reads one input: the number type in
// the high byte, the component count in the low one, or 0 if the input is
// not read or does not come from the vertex data.
std::uint32_t formatWordFor(const ProgramDraw::Attribute& attribute) {
    if (attribute.components == 0) {
        return 0;
    }
    return (attribute.type << 8) | attribute.components;
}

double millisecondsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
        .count();
}

} // namespace

ProgramShaderCache::ProgramShaderCache(SDL_GPUDevice* device, std::filesystem::path saveFolder)
    : device_(device), saveFolder_(std::move(saveFolder)),
      compilerVersion_(shader_compiler::compilerVersion()) {}

ProgramShaderCache::~ProgramShaderCache() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_all();
    for (std::thread& worker : workers_) {
        worker.join(); // Waits for a shader being compiled, if any.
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
    if (compilerVersion_.empty()) {
        saveFolder_.clear();
    }
    if (!saveFolder_.empty()) {
        std::error_code error;
        std::filesystem::create_directories(saveFolder_, error);

        if (error) {
            retricky::core::logWarning("window", "Compiled shaders will not be saved: could not "
                                                 "make the folder " +
                                                     saveFolder_.string() + ": " + error.message());
            saveFolder_.clear();
        }
    }

    // The shader for ready-made vertices first: it is small, and most
    // screens use it.
    screenVertexEntry_.kind = kScreenVertices;
    queue_.emplace_back(&screenVertexKey_, &screenVertexEntry_);

    const unsigned workers = std::clamp(std::thread::hardware_concurrency() / 2, 1u, kMostWorkers);
    for (unsigned worker = 0; worker < workers; ++worker) {
        workers_.emplace_back(&ProgramShaderCache::work, this);
    }
    return true;
}

SDL_GPUShader* ProgramShaderCache::vertexShaderFor(
    const std::shared_ptr<const std::vector<std::uint32_t>>& instructions,
    const std::array<ProgramDraw::Attribute, 16>& attributes) {
    if (!instructions) {
        return nullptr;
    }

    KnownKey knownKey{instructions.get(), {}};
    for (std::size_t input = 0; input < attributes.size(); ++input) {
        knownKey.second[input] = formatWordFor(attributes[input]);
    }

    auto known = known_.find(knownKey);
    if (known != known_.end()) {
        return known->second.entry->shader;
    }

    // Inputs the program does not read are left out of the shader's key, so
    // that draws differing only in those share a shader.
    const std::uint32_t inputsRead = vertex_program::inputsRead(*instructions);
    std::vector<std::uint32_t> key{kVertexProgram};
    for (std::size_t input = 0; input < 16; ++input) {
        key.push_back((inputsRead >> input) & 1 ? knownKey.second[input] : 0);
    }

    key.insert(key.end(), instructions->begin(), instructions->end());
    return remember(knownKey, instructions, std::move(key))->shader;
}

SDL_GPUShader*
ProgramShaderCache::pixelShaderFor(const std::shared_ptr<const PixelShader>& pixelShader,
                                   bool alphaTest) {
    const std::uint32_t testWord = alphaTest ? 1 : 0;
    if (!pixelShader) {
        Entry*& entry = noPixelShaderEntries_[testWord];

        if (entry == nullptr) {
            entry = findOrQueue({kPixelShader, testWord});
        }

        return entry->shader;
    }

    KnownKey knownKey{pixelShader.get(), {}};
    knownKey.second[0] = testWord;
    auto known = known_.find(knownKey);
    if (known != known_.end()) {
        return known->second.entry->shader;
    }

    // The constant colours are left out of the key: they reach the shader as
    // uniforms.
    std::vector<std::uint32_t> key{kPixelShader, testWord};
    for (std::size_t word = 0; word < pixelShader->definition.size(); ++word) {
        key.push_back(combiner_shader::isConstantWord(word) ? 0 : pixelShader->definition[word]);
    }

    return remember(knownKey, pixelShader, std::move(key))->shader;
}

ProgramShaderCache::Entry* ProgramShaderCache::remember(const KnownKey& knownKey,
                                                        std::shared_ptr<const void> object,
                                                        std::vector<std::uint32_t> key) {
    Entry* entry = findOrQueue(std::move(key));
    known_.emplace(knownKey, Known{std::move(object), entry});
    return entry;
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

    // Saved shaders read back are logged as one line once a frame brings no
    // more, as there can be hundreds when the game starts.
    bool anyFromDisk = false;
    for (Entry* entry : finished) {
        anyFromDisk = anyFromDisk || entry->fromDisk;

        // The worker is done with the entry, so no lock is needed from here.
        if (entry->state == Entry::State::kCompiled && entry->shader == nullptr) {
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

    if (!anyFromDisk && unloggedFromDisk_ > 0) {
        retricky::core::logInfo("window", std::to_string(unloggedFromDisk_) +
                                              " saved shaders read back instead of compiled");
        unloggedFromDisk_ = 0;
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
        if (entry.fromDisk) {
            ++unloggedFromDisk_; // Logged together by collectFinished.
            return;
        }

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
        const std::span<const std::uint32_t> formats = words.first(16);
        const std::span<const std::uint32_t> instructions = words.subspan(16);
        source = vertex_program::hlslShaderFor(instructions, formats);
        size = instructions.size() / 4;
    } else if (key[0] == kPixelShader) {
        const bool alphaTest = words[0] != 0;
        const std::span<const std::uint32_t> definition = words.subspan(1);
        source = combiner_shader::hlslShaderFor(definition, alphaTest);
        stage = SDL_GPU_SHADERSTAGE_FRAGMENT;

        if (definition.size() >= combiner_shader::kDefinitionWords) {
            size = std::min<std::size_t>(definition[53] & 0xFF, 8); // The stage count.
        }
    } else {
        source.assign(reinterpret_cast<const char*>(screen_vert_hlsl), sizeof(screen_vert_hlsl));
    }

    shader_compiler::CompiledShader compiled;
    std::string error;
    bool compiledOk = false;
    bool fromDisk = false;
    if (source.empty()) {
        error = "the vertex program changes constants, which only the general shader can do";
    } else {
        const std::filesystem::path savedFile = savedFileFor(source, stage);
        if (!savedFile.empty() && readSaved(savedFile, compiled)) {
            compiledOk = true;
            fromDisk = true;
        } else {
            compiledOk = shader_compiler::compile(source, stage, compiled, error);

            if (compiledOk && !savedFile.empty()) {
                save(savedFile, compiled);
            }
        }
    }

    // Metal compiles the text when the shader is made. That is too slow for the window
    // thread, so it happens here.
    SDL_GPUShader* shader = nullptr;
    if (compiledOk && compiled.format == SDL_GPU_SHADERFORMAT_MSL) {
        shader = makeShader(compiled, stage, static_cast<Kind>(key[0]));
        if (shader == nullptr) {
            compiledOk = false;
            error = SDL_GetError();
        }
    }

    std::lock_guard<std::mutex> lock(mutex_);
    entry.shader = shader;
    entry.compiled = std::move(compiled);
    entry.error = std::move(error);
    entry.fromDisk = fromDisk;
    entry.compileMilliseconds = millisecondsSince(start);
    entry.size = size;
    entry.state = compiledOk ? Entry::State::kCompiled : Entry::State::kFailed;
    finished_.push_back(&entry);
}

// Saved shaders are named by a hash of the compiler, the stage and the
// source, so a change to any of them (a newer ReTricky writing different
// HLSL, say) means a new file rather than a wrong shader. Old files are left
// behind; the folder can be deleted at any time.
std::filesystem::path ProgramShaderCache::savedFileFor(const std::string& source,
                                                       SDL_GPUShaderStage stage) const {
    if (saveFolder_.empty()) {
        return {};
    }
    std::uint64_t hash = hashOf(compilerVersion_);
    hash = hashOf(stage == SDL_GPU_SHADERSTAGE_VERTEX ? "vertex" : "pixel", hash);
    hash = hashOf(source, hash);
    char name[32];
    std::snprintf(name, sizeof(name), "%016llx.shader", static_cast<unsigned long long>(hash));
    return saveFolder_ / name;
}

bool ProgramShaderCache::readSaved(const std::filesystem::path& file,
                                   shader_compiler::CompiledShader& compiled) const {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return false;
    }
    std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::size_t headerSize = sizeof(kSavedMagic) + sizeof(std::uint32_t);
    if (bytes.size() <= headerSize || !std::equal(kSavedMagic, kSavedMagic + 4, bytes.begin())) {
        return false;
    }
    std::uint32_t format = 0;
    std::memcpy(&format, bytes.data() + sizeof(kSavedMagic), sizeof(format));
    compiled.format = static_cast<SDL_GPUShaderFormat>(format);
    compiled.code.assign(bytes.begin() + static_cast<std::ptrdiff_t>(headerSize), bytes.end());
    return true;
}

void ProgramShaderCache::save(const std::filesystem::path& file,
                              const shader_compiler::CompiledShader& compiled) const {
    // Written under another name first and then renamed, so a game that
    // stops halfway never leaves a cut-off file to be read back. The name
    // includes the thread, in case two workers save the same shader.
    std::filesystem::path partFile = file;
    partFile +=
        "." + std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id())) + ".part";
    {
        std::ofstream out(partFile, std::ios::binary | std::ios::trunc);
        if (!out) {
            return;
        }

        const std::uint32_t format = compiled.format;
        out.write(kSavedMagic, sizeof(kSavedMagic));
        out.write(reinterpret_cast<const char*>(&format), sizeof(format));
        out.write(reinterpret_cast<const char*>(compiled.code.data()),
                  static_cast<std::streamsize>(compiled.code.size()));
        if (!out) {
            return;
        }
    }

    std::error_code error;
    std::filesystem::rename(partFile, file, error);
    if (error) {
        std::filesystem::remove(partFile, error);
    }
}

SDL_GPUShader* ProgramShaderCache::makeShader(const shader_compiler::CompiledShader& compiled,
                                              SDL_GPUShaderStage stage, Kind kind) {
    SDL_GPUShaderCreateInfo info{};
    info.code = compiled.code.data();
    info.code_size = compiled.code.size();
    info.entrypoint = compiled.entryPoint;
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
