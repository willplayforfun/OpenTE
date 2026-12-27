#pragma once

#include <SDL.h>

#include <string>

#include "audio/audio_system.h"
#include "render/font_cache.h"
#include "render/sprite_cache.h"
#include "ui/widget.h"

namespace opente::gameplay {

/// The window a right click on a signpost opens.
class SignpostWindow : public ui::Widget {
public:
    struct Content {
        std::string sign_id;
        std::string title;    // the signpost's name
        std::string desc;     // sign.labl.desc
        std::string combat;   // sign.labl.disa
        std::string button;   // sign.labl.swit
        std::string mate_id;  // the signpost the button goes to
    };

    /// `anchor` is the signpost's place on the UI canvas; the window opens
    /// centred on it.
    SignpostWindow(render::SpriteCache& sprites, audio::AudioSystem& audio, Content content,
                   SDL_Point anchor);

    void layout(ui::Rect canvas) override;  // keeps the window on the canvas
    void render(SDL_Renderer* renderer, ui::FontCache& fonts) const override;
    bool handle_event(const SDL_Event& e) override;
    // While being dragged it sees events first, so another window under the
    // cursor can't swallow the button release.
    bool wants_event_priority() const override { return dragging_; }
    int layer() const override { return 1; }

    const Content& content() const { return content_; }
    /// Set by the buttons; the owner closes the window once the event is done.
    bool switch_requested() const { return switch_requested_; }
    bool close_requested() const { return close_requested_; }

private:
    enum class Button { None, Close, Switch };

    /// A rect given relative to the window's corner.
    ui::Rect at(int x, int y, int w, int h) const;
    Button button_at(int x, int y) const;
    void draw_frame(SDL_Renderer* renderer, const std::string& sprite,
                    const ui::Rect& box, int frame) const;

    render::SpriteCache* sprites_;
    Content content_;
    SDL_Point position_;  // top-left
    ui::Rect canvas_;
    bool dragging_ = false;
    SDL_Point grab_{};  // cursor offset from the corner while dragging
    Button pressed_ = Button::None;
    audio::AudioSystem* audio_;
    bool switch_requested_ = false;
    bool close_requested_ = false;
};

}  // namespace opente::gameplay
