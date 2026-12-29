#include "rml_sdl_system.h"

#include <RmlUi/Core/Element.h>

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

void RmlSdlSystem::SetClipboardText(const Rml::String& text) {
    SDL_SetClipboardText(text.c_str());
}

void RmlSdlSystem::GetClipboardText(Rml::String& text) {
    char* copied = SDL_GetClipboardText();
    text = copied != nullptr ? copied : "";
    SDL_free(copied);
}

void RmlSdlSystem::ActivateKeyboard(Rml::Vector2f, float) {
    SDL_StartTextInput(window_);
}

void RmlSdlSystem::DeactivateKeyboard() {
    SDL_StopTextInput(window_);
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

bool passTextEvent(Rml::Context& context, const SDL_Event& event) {
    Rml::Element* field = context.GetFocusElement();
    if (field == nullptr || field->GetTagName() != "input" ||
        field->GetAttribute<Rml::String>("type", "") != "text" || !field->IsVisible(true)) {
        return false;
    }

    if (event.type == SDL_EVENT_TEXT_INPUT) {
        context.ProcessTextInput(Rml::String(event.text.text));
        return true;
    }
    if (event.type != SDL_EVENT_KEY_DOWN) {
        return false;
    }

    int modifiers = 0;
    if ((event.key.mod & SDL_KMOD_SHIFT) != 0) {
        modifiers |= Rml::Input::KM_SHIFT;
    }
    if ((event.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0) {
        modifiers |= Rml::Input::KM_CTRL;
    }

    const auto pass = [&](Rml::Input::KeyIdentifier key) {
        context.ProcessKeyDown(key, modifiers);
        return true;
    };
    switch (event.key.key) {
    case SDLK_BACKSPACE:
        return pass(Rml::Input::KI_BACK);
    case SDLK_DELETE:
        return pass(Rml::Input::KI_DELETE);
    case SDLK_LEFT:
        return pass(Rml::Input::KI_LEFT);
    case SDLK_RIGHT:
        return pass(Rml::Input::KI_RIGHT);
    case SDLK_HOME:
        return pass(Rml::Input::KI_HOME);
    case SDLK_END:
        return pass(Rml::Input::KI_END);
    case SDLK_A:
        return pass(Rml::Input::KI_A);
    case SDLK_C:
        return pass(Rml::Input::KI_C);
    case SDLK_V:
        return pass(Rml::Input::KI_V);
    case SDLK_X:
        return pass(Rml::Input::KI_X);
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_ESCAPE:
        field->Blur();
        return true;
    case SDLK_TAB:
    case SDLK_UP:
    case SDLK_DOWN:
        field->Blur();
        return false; // On to the next button.
    default:
        return true; // Its letter comes as typed text.
    }
}

} // namespace retricky::launcher
