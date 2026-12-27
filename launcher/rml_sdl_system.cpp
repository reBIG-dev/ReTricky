#include "rml_sdl_system.h"

#include <cstdio>

namespace retricky::launcher {

RmlSdlSystem::RmlSdlSystem(const std::filesystem::path& logFile)
    : arrow_(SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT)),
      hand_(SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER)) {
    std::error_code problem;
    std::filesystem::create_directories(logFile.parent_path(), problem);
    log_ = SDL_IOFromFile(logFile.string().c_str(), "w");
}

RmlSdlSystem::~RmlSdlSystem() {
    SDL_DestroyCursor(arrow_);
    SDL_DestroyCursor(hand_);
    if (log_) {
        SDL_CloseIO(log_);
    }
}

double RmlSdlSystem::GetElapsedTime() {
    return static_cast<double>(SDL_GetTicksNS()) / 1e9;
}

bool RmlSdlSystem::LogMessage(Rml::Log::Type type, const Rml::String& message) {
    const char* kind = "Info";
    if (type == Rml::Log::LT_ERROR || type == Rml::Log::LT_ASSERT) {
        kind = "Error";
    } else if (type == Rml::Log::LT_WARNING) {
        kind = "Warning";
    }
    std::fprintf(stderr, "%s: %s\n", kind, message.c_str());
    if (log_) {
        SDL_IOprintf(log_, "%s: %s\n", kind, message.c_str());
        SDL_FlushIO(log_);
    }
    return true;
}

void RmlSdlSystem::SetMouseCursor(const Rml::String& name) {
    SDL_SetCursor(name == "pointer" ? hand_ : arrow_);
}

void passMouseEvent(Rml::Context& context, const SDL_Event& event, float pixelsPerPoint) {
    auto pixels = [pixelsPerPoint](float value) {
        return static_cast<int>(value * pixelsPerPoint);
    };

    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        context.ProcessMouseMove(pixels(event.motion.x), pixels(event.motion.y), 0);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        // RmlUi numbers the buttons 0 (left), 1 (right), 2 (middle).
        int button = 0;

        if (event.button.button == SDL_BUTTON_RIGHT) {
            button = 1;
        } else if (event.button.button == SDL_BUTTON_MIDDLE) {
            button = 2;
        }

        context.ProcessMouseMove(pixels(event.button.x), pixels(event.button.y), 0);
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
            context.ProcessMouseButtonDown(button, 0);
        } else {
            context.ProcessMouseButtonUp(button, 0);
        }
        break;
    }
    case SDL_EVENT_MOUSE_WHEEL:
        context.ProcessMouseWheel(Rml::Vector2f(-event.wheel.x, -event.wheel.y), 0);
        break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        context.ProcessMouseLeave();
        break;
    default:
        break;
    }
}

} // namespace retricky::launcher
