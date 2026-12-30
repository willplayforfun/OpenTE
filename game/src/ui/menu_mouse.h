#pragma once

// Follows the mouse over the parts of a menu screen.

#include <SDL.h>

#include "audio/audio_system.h"
#include "ui/hold_repeat.h"

namespace opente::ui {

/// What of a screen is at a point. `Part` is the screen's enum, with `None`,
/// `Up` and `Down` among its values.
template <class Part>
struct MenuHit {
    Part part = Part::None;
    int index = 0;  // which of several alike
    bool operator==(const MenuHit&) const = default;
};

/// Which part is under the mouse and which is held, and the clicks on them. A
/// part is clicked when the button goes down and up on it, except the arrows
/// `Up` and `Down`, which act as they are pressed and again while held. The
/// screen gives `hit(x, y)`, the part at a point, and `act(target, clicks)`.
template <class Part>
class MenuMouse {
public:
    using Hit = MenuHit<Part>;

    /// `silent` makes no button sounds.
    explicit MenuMouse(Part silent = Part::None) : silent_(silent) {}

    template <class HitAt, class Act>
    void handle_event(const SDL_Event& event, audio::AudioSystem& audio, HitAt hit, Act act) {
        if (event.type == SDL_MOUSEMOTION) {
            hovered_ = hit(event.motion.x, event.motion.y);
        } else if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
            pressed_ = hit(event.button.x, event.button.y);
            if (sounds(pressed_.part)) audio.button_down();
            if (arrow(pressed_.part)) {
                repeat_.start();
                act(pressed_, 1);
            }
        } else if (event.type == SDL_MOUSEBUTTONUP && event.button.button == SDL_BUTTON_LEFT) {
            const Hit target = hit(event.button.x, event.button.y);
            if (target == pressed_ && target.part != Part::None) {
                if (sounds(target.part)) audio.button_up();
                if (!arrow(target.part)) act(target, static_cast<int>(event.button.clicks));
            }
            pressed_ = {};
            hovered_ = hit(event.button.x, event.button.y);  // acting may have changed it
        }
    }

    /// Acts again for a held arrow, while `usable`. Call once a frame.
    template <class Act>
    void update(float dt, audio::AudioSystem& audio, bool usable, Act act) {
        // `hovered_` is as of the last movement, hence `usable` as well.
        if (!arrow(pressed_.part) || !(hovered_ == pressed_) || !usable || !repeat_.due(dt))
            return;
        audio.button_down();
        act(pressed_, 1);
    }

    bool over(Part part) const { return hovered_.part == part; }
    bool held(Part part) const { return pressed_.part == part; }
    Hit pressed() const { return pressed_; }
    void reset() { hovered_ = pressed_ = {}; }

private:
    static bool arrow(Part part) { return part == Part::Up || part == Part::Down; }
    bool sounds(Part part) const { return part != Part::None && part != silent_; }

    Part silent_;
    Hit hovered_;
    Hit pressed_;
    HoldRepeat repeat_;
};

}  // namespace opente::ui
