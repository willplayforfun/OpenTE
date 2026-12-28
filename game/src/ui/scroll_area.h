#pragma once

// A box whose contents scroll up and down, with the standard scrollbar in its
// right edge while they do not fit.

#include <SDL.h>

#include "audio/audio_system.h"
#include "render/sprite_cache.h"
#include "ui/hold_repeat.h"
#include "ui/widget.h"

namespace opente::ui {

class ScrollArea {
public:
    static constexpr int kBarW = 16;

    /// Where it is, how tall the contents are and how far one step goes.
    void set(const Rect& box, int content_height, int step);
    void reset() { offset_ = 0; }
    /// Scrolls just far enough, in turns of the wheel, to show the contents from
    /// `top` to `bottom`.
    void reveal(int top, int bottom);

    const Rect& box() const { return box_; }
    /// How far the contents are scrolled up, in pixels.
    int offset() const { return offset_; }

    /// Wheel, arrows, thumb and track. True if the event was its own.
    bool handle_event(const SDL_Event& e, audio::AudioSystem& audio);
    /// Repeats an arrow or the track while it is held. Call once a frame.
    void update(float dt, audio::AudioSystem& audio);
    /// Draws the bar, if there is anything to scroll.
    void render_bar(SDL_Renderer* renderer, render::SpriteCache& sprites) const;

private:
    enum class Part { None, Up, Down, PageUp, PageDown, Thumb };
    struct Parts {
        Rect up, down, track, thumb;
    };

    bool scrollable() const { return content_ > box_.h; }
    Parts parts() const;
    Part part_at(int x, int y) const;
    void scroll(int by);
    /// Moves as far as one press of an arrow or the track does.
    void step(Part part);

    Rect box_;
    int content_ = 0;
    int step_ = 1;
    int offset_ = 0;
    Part held_ = Part::None;
    int grab_ = 0;  // where in the thumb it is held
    SDL_Point pointer_{};
    HoldRepeat repeat_;
};

}  // namespace opente::ui
