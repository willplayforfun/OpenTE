#pragma once

// A box whose contents scroll up and down, with the standard scrollbar in its
// right edge while they do not fit.

#include <SDL.h>

#include "audio/audio_system.h"
#include "ui/widget.h"

namespace opente::ui {

class ScrollArea {
public:
    static constexpr int kBarW = 16;

    /// Where it is, how tall the contents are and how far one step goes.
    void set(const Rect& box, int content_height, int step);
    void reset() { offset_ = 0; }

    const Rect& box() const { return box_; }
    /// How far the contents are scrolled up, in pixels.
    int offset() const { return offset_; }

    /// Wheel, arrows, thumb and track. True if the event was its own.
    bool handle_event(const SDL_Event& e, audio::AudioSystem& audio);
    /// Repeats a held arrow or track. Call once a frame.
    void update(float dt);
    /// Draws the bar, if there is anything to scroll. `sheet` is
    /// `ui.a_ui.stdc.vscr` (see ui/skin.h).
    void render_bar(SDL_Renderer* renderer, SDL_Texture* sheet) const;

private:
    struct Parts {
        Rect up, down, track, thumb;
    };

    bool scrollable() const { return content_ > box_.h; }
    Parts parts() const;
    void scroll(int by);

    Rect box_;
    int content_ = 0;
    int step_ = 1;
    int offset_ = 0;
    int held_ = 0;  // -2/+2 an arrow up or down, -1/+1 the track
    bool dragging_ = false;
    int grab_ = 0;  // where in the thumb it is held
    int mouse_y_ = 0;
    float wait_ = 0.0f;
};

}  // namespace opente::ui
