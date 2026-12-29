#pragma once

#include <SDL.h>

#include <utility>

#include "audio/audio_system.h"

namespace opente::ui {

/// Follows the left mouse button over a dialog's buttons: one is clicked when
/// the mouse goes both down and up on it. `Id` tells the buttons apart, and
/// `kNone` stands for none of them.
template <class Id, Id kNone>
class ButtonPress {
public:
    /// The button an event clicks, or `kNone`. `hit(x, y)` gives the button at a
    /// point.
    template <class Hit>
    Id handle_event(const SDL_Event& event, audio::AudioSystem& audio, Hit hit) {
        if ((event.type != SDL_MOUSEBUTTONDOWN && event.type != SDL_MOUSEBUTTONUP) ||
            event.button.button != SDL_BUTTON_LEFT)
            return kNone;
        const Id target = hit(event.button.x, event.button.y);
        if (event.type == SDL_MOUSEBUTTONDOWN) {
            held_ = target;
            if (target != kNone) audio.button_down();
            return kNone;
        }
        if (std::exchange(held_, kNone) != target || target == kNone) return kNone;
        audio.button_up();
        return target;
    }

    /// Whether the mouse went down on this button and is not up yet.
    bool held(Id button) const { return held_ == button; }
    void reset() { held_ = kNone; }

private:
    Id held_ = kNone;
};

}  // namespace opente::ui
