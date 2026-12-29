#pragma once

#include <SDL.h>

#include <optional>
#include <string>

#include "render/font_cache.h"

namespace opente::gameplay {

/// A question put to the player in the middle of the game. While one is open the
/// clock stands still and it gets every event; the scene never has two open.
class Popup {
public:
    virtual ~Popup() = default;

    virtual bool dialog_open() const = 0;
    virtual void handle_dialog_event(const SDL_Event& ui_event) = 0;
    virtual void render_dialog(SDL_Renderer* renderer, render::FontCache& fonts) const = 0;
    /// The size of the UI canvas, for a window that is laid out on it.
    virtual void set_dialog_canvas(int /*width*/, int /*height*/) {}

    /// Opens it if there is something waiting to be asked. Called once a frame
    /// while no pop-up is open.
    virtual void open_if_waiting() {}
    /// Whether the "Paused" notice shows while it is open.
    virtual bool shows_paused() const { return true; }
    /// The bottom bar's text while it is open; nothing to leave that to what is
    /// behind it.
    virtual std::optional<std::string> dialog_hint() const { return std::nullopt; }
};

}  // namespace opente::gameplay
