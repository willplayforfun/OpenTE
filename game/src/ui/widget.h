#pragma once

#include <SDL.h>

namespace opente::render { class BitmapFont; class FontCache; }

namespace opente::ui {

using Font      = opente::render::BitmapFont;
using FontCache = opente::render::FontCache;

/// Screen-space rectangle used for widget bounds and hit-testing.
struct Rect {
    int x = 0, y = 0, w = 0, h = 0;

    bool contains(int px, int py) const noexcept {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
    SDL_Rect to_sdl() const noexcept { return {x, y, w, h}; }
};

/// `r` moved by `dx`, `dy`: a rect given relative to a corner, put in its place.
constexpr Rect shifted(const Rect& r, int dx, int dy) {
    return {r.x + dx, r.y + dy, r.w, r.h};
}

/// Base class for all UI widgets. The lifecycle is:
///   1. layout(bounds) — called once (or on window resize) to assign bounds.
///   2. render()/handle_event() — called each frame/event thereafter.
///
/// `fonts` passed to render() is the shared font cache; individual atlases
/// returned by it may be null if not found, so implementations must degrade
/// gracefully (e.g. draw a tinted rect instead of text). Generic widgets can
/// use `fonts.ui()` for the default UI font.
///
/// Coordinates are always screen-space pixels, unaffected by the game camera.
class Widget {
public:
    virtual ~Widget() = default;

    /// Assigns the widget's screen-space bounds. Implementations that contain
    /// children must override this to propagate layout to them.
    virtual void layout(Rect bounds) { bounds_ = bounds; }

    /// Draws the widget. Pull the needed face/size from `fonts`.
    virtual void render(SDL_Renderer* renderer, FontCache& fonts) const = 0;

    /// Optional top-most pass, drawn after the entire dialog stack. Used for
    /// transient overlays (e.g. the HUD's open dropdown) that must sit above
    /// any panels regardless of z-order. Default: nothing.
    virtual void render_overlay(SDL_Renderer* /*renderer*/,
                                FontCache& /*fonts*/) const {}

    /// While true, this widget gets first crack at events, ahead of the dialog
    /// stack — pairs with render_overlay() so an open overlay also captures
    /// input. Default: false.
    virtual bool wants_event_priority() const { return false; }

    /// Which level of the dialog stack it belongs to: a higher one is drawn
    /// over, and hears events before, a lower one. 0 for side panels, 1 for
    /// windows over the map.
    virtual int layer() const { return 0; }

    /// Handles an SDL event. Returns true if the event was consumed and should
    /// not be forwarded to widgets below this one in the z-order.
    virtual bool handle_event(const SDL_Event& e) = 0;

    const Rect& bounds() const noexcept { return bounds_; }

protected:
    Rect bounds_{};
};

}  // namespace opente::ui
