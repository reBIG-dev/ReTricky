// Connects RmlUi to SDL: the clock, log messages, the mouse pointer's shape,
// and the window's mouse events.
#pragma once

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/SystemInterface.h>

#include <SDL3/SDL.h>

namespace retricky::launcher {

class RmlSdlSystem : public Rml::SystemInterface {
  public:
    RmlSdlSystem();
    ~RmlSdlSystem() override;

    double GetElapsedTime() override;
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override;
    // "pointer" shows a hand (over buttons); anything else the usual arrow.
    void SetMouseCursor(const Rml::String& name) override;

  private:
    SDL_Cursor* arrow_;
    SDL_Cursor* hand_;
};

// Passes a mouse event from the window on to the screens. Positions are
// scaled from window coordinates to pixels by pixelsPerPoint.
void passMouseEvent(Rml::Context& context, const SDL_Event& event, float pixelsPerPoint);

} // namespace retricky::launcher
