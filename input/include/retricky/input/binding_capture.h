// Waits for the player to press the key or controller button they want for a
// control. Used by the launcher's Controls tab and the game's settings menu,
// which hand it their events before looking at them themselves.
#pragma once

#include "retricky/settings/controls.h"

#include <SDL3/SDL.h>

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace retricky::input {

class BindingCapture {
  public:
    enum class Answer {
        kNotMine,     // The event is for someone else.
        kWaiting,     // The event is used up; nothing is chosen yet.
        kChosen,      // The player pressed something: see input().
        kReserved,    // They pressed a key ReTricky needs itself; still waiting.
        kCancelled,   // They changed their mind.
        kClickedAway, // They clicked: no longer waiting, and the click still counts.
    };

    // Starts waiting for a key or a controller button. Every controller must
    // be open already.
    void start(settings::Device device);

    void cancel() {
        device_.reset();
    }

    bool waiting() const {
        return device_.has_value();
    }

    // Looks at an event. A click ends the wait, unless it is the second one of
    // a double click. The other device cancels it: Escape while waiting for a
    // controller button, B while waiting for a key.
    Answer handle(const SDL_Event& event);

    // Gives up when nothing was pressed for a while. Call every frame; returns
    // true once, when that happens.
    bool gaveUp();

    // For showing how long is left, from 5 down to 1.
    int secondsLeft() const;

    // The name of what the player pressed, after kChosen.
    const std::string& input() const {
        return input_;
    }

  private:
    Answer handleKey(const SDL_KeyboardEvent& key);
    Answer handleButton(const SDL_GamepadButtonEvent& button);
    Answer handleAxis(const SDL_GamepadAxisEvent& axis);
    Answer choose(const std::string& name);

    // A controller's stick or trigger.
    using PadAxis = std::pair<SDL_JoystickID, Uint8>;

    std::optional<settings::Device> device_; // What is waited for.
    Uint64 startedAt_ = 0;                   // In milliseconds since SDL started.
    Uint64 giveUpAt_ = 0;
    std::string input_;
    // Sticks and triggers pushed since before the wait began; they only count
    // once they have been let go of.
    std::vector<PadAxis> alreadyPushed_;
    // The key just chosen, until it is let go of: it repeats while held.
    SDL_Scancode chosenKey_ = SDL_SCANCODE_UNKNOWN;
    // The controller button just chosen, and until when another press of it is
    // the same one: some programs show one controller to games as two.
    int chosenButton_ = SDL_GAMEPAD_BUTTON_INVALID;
    Uint64 sameButtonUntil_ = 0;
};

} // namespace retricky::input
