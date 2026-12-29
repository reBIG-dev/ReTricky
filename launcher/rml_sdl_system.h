// Connects RmlUi to SDL: the clock, log messages, the mouse pointer's shape,
// the clipboard, and the window's mouse events and typed text.
#pragma once

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/SystemInterface.h>

#include <SDL3/SDL.h>

#include <filesystem>

namespace retricky::launcher {

class RmlSdlSystem : public Rml::SystemInterface {
  public:
    // Messages are written to logFile (made fresh each start) as well as to
    // the console, so problems can be seen on Windows, which has no console.
    explicit RmlSdlSystem(const std::filesystem::path& logFile);
    ~RmlSdlSystem() override;
    RmlSdlSystem(const RmlSdlSystem&) = delete;
    RmlSdlSystem& operator=(const RmlSdlSystem&) = delete;

    double GetElapsedTime() override;
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override;
    // "pointer" shows a hand (over buttons); anything else the usual arrow.
    void SetMouseCursor(const Rml::String& name) override;

    // The window that is typed in. Call once it is open.
    void setWindow(SDL_Window* window) {
        window_ = window;
    }
    void SetClipboardText(const Rml::String& text) override;
    void GetClipboardText(Rml::String& text) override;
    // Called when the player starts and stops typing in a text field.
    void ActivateKeyboard(Rml::Vector2f caret, float lineHeight) override;
    void DeactivateKeyboard() override;

  private:
    SDL_Cursor* arrow_;
    SDL_Cursor* hand_;
    SDL_IOStream* log_ = nullptr;
    SDL_Window* window_ = nullptr;
};

// Passes a mouse event from the window on to the screens. Positions are
// scaled from window coordinates to pixels by pixelsPerPoint.
void passMouseEvent(Rml::Context& context, const SDL_Event& event, float pixelsPerPoint);

// Passes a key or typed text on to the text field that is typed in, if there is one. Returns
// whether it was for that. Enter, Escape, Tab, up and down leave the field.
bool passTextEvent(Rml::Context& context, const SDL_Event& event);

} // namespace retricky::launcher
