#pragma once

#include <SDL.h>

#include <string>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "render/font_cache.h"
#include "render/sprite_cache.h"
#include "sim/game_session.h"
#include "ui/widget.h"

namespace opente::gameplay {

/// The window a click on a workshop opens: its lines, what each needs and how
/// far along it is, its money and owner, and a button to buy it while nobody
/// owns it. See spec/ui.md "Production window".
class ProductionWindow : public ui::Widget {
public:
    /// The workshop at tile `(x, y)` of a region. `anchor` is its place on the
    /// UI canvas; the window opens centred on it.
    ProductionWindow(const data::DataRegistry& registry, sim::GameSession& session,
                     render::SpriteCache& sprites, audio::AudioSystem& audio, int region,
                     int x, int y, SDL_Point anchor);

    void layout(ui::Rect canvas) override;  // sizes the window and keeps it on the canvas
    void render(SDL_Renderer* renderer, ui::FontCache& fonts) const override;
    bool handle_event(const SDL_Event& e) override;
    bool wants_event_priority() const override { return dragging_; }
    int layer() const override { return 1; }

    int region() const { return region_; }
    int tile_x() const { return x_; }
    int tile_y() const { return y_; }
    /// Set by the close button, or when the building is gone.
    bool close_requested() const {
        return close_requested_ || !session_->workshop_at(region_, x_, y_);
    }
    /// Why the last button could not be carried out (a `uist.mess` code), if so.
    const char* take_refusal();
    /// The hint for the thing at a point, "" if there is none.
    std::string hint(int x, int y) const;

private:
    enum class Part { None, Close, Purchase, Off, Auto, Active };
    struct Button {
        Part part = Part::None;
        std::string commodity;  // of a line's button
    };

    ui::Rect at(int x, int y, int w, int h) const;
    Button button_at(int x, int y) const;
    ui::Rect purchase_box() const;
    bool owned_by_player() const;

    const data::DataRegistry* registry_;
    sim::GameSession* session_;
    render::SpriteCache* sprites_;
    audio::AudioSystem* audio_;
    int region_;
    int x_;
    int y_;

    SDL_Point position_;  // top-left
    ui::Rect canvas_;
    int lines_ = 0;  // as last laid out
    bool dragging_ = false;
    SDL_Point grab_{};  // cursor offset from the corner while dragging
    Button held_;       // the button the mouse is down on
    bool close_requested_ = false;
    const char* refusal_ = nullptr;
};

}  // namespace opente::gameplay
