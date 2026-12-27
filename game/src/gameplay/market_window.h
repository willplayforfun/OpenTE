#pragma once

#include <SDL.h>

#include <optional>
#include <string>
#include <vector>

#include "audio/audio_system.h"
#include "data/registry.h"
#include "render/font_cache.h"
#include "render/sprite_cache.h"
#include "sim/game_session.h"
#include "ui/scroll_area.h"
#include "ui/widget.h"

namespace opente::gameplay {

/// The window a right click on a market opens: its goods, prices and queues.
/// It reads the market afresh each time it is drawn. See spec/ui.md "Market
/// window".
class MarketWindow : public ui::Widget {
public:
    /// The market at tile `(x, y)` of a region. `anchor` is its place on the UI
    /// canvas; the window opens centred on it.
    MarketWindow(const data::DataRegistry& registry, sim::GameSession& session,
                 render::SpriteCache& sprites, audio::AudioSystem& audio, int region, int x,
                 int y, SDL_Point anchor);

    void layout(ui::Rect canvas) override;  // keeps the window on the canvas
    void render(SDL_Renderer* renderer, ui::FontCache& fonts) const override;
    bool handle_event(const SDL_Event& e) override;
    // While something is held it sees events first, so another window under the
    // cursor can't swallow the button release.
    bool wants_event_priority() const override { return dragging_ || held_; }
    int layer() const override { return 1; }

    /// Once a frame.
    void update(float dt);

    int region() const { return region_; }
    int tile_x() const { return x_; }
    int tile_y() const { return y_; }
    /// Set by the close button, or when the market is gone.
    bool close_requested() const { return close_requested_ || !market(); }
    /// What the upgrade button asked for that could not be done, once: the
    /// `uist.mess.<code>` key. Null otherwise.
    const char* take_refusal();
    /// The radius the pointer is offering on the upgrade button, 0 if none.
    int previewed_radius() const;
    /// The hint for the thing at a point, "" if there is none.
    std::string hint(int x, int y) const;

private:
    enum class Button { None, Close, Upgrade };

    /// An icon in the bottom strip, for one buyer or one unit on offer.
    struct Icon {
        ui::Rect box;
        std::string sprite;
        std::string hint;
    };

    const sim::Market* market() const;
    /// The goods in the order they are listed.
    std::vector<std::string> rows(const sim::Market& market) const;
    /// The good whose row is at a point, "" if none.
    std::string row_at(int x, int y) const;
    std::vector<Icon> queue_icons(const sim::Market& market) const;
    /// A rect given relative to the window's corner.
    ui::Rect at(int x, int y, int w, int h) const;
    Button button_at(int x, int y) const;
    /// The market's name. Markets have no names of their own yet, so it is the
    /// kind of building.
    std::string name(const sim::Market& market) const;

    void draw_header(SDL_Renderer* renderer, ui::FontCache& fonts,
                     const sim::Market& market) const;
    void draw_row(SDL_Renderer* renderer, ui::FontCache& fonts, const sim::Market& market,
                  const std::string& good, const ui::Rect& row) const;
    void draw_footer(SDL_Renderer* renderer, ui::FontCache& fonts,
                     const sim::Market& market) const;

    const data::DataRegistry* registry_;
    sim::GameSession* session_;
    render::SpriteCache* sprites_;
    audio::AudioSystem* audio_;
    int region_;
    int x_;
    int y_;

    SDL_Point position_;  // top-left
    ui::Rect canvas_;
    ui::ScrollArea list_;
    std::string selected_;  // the good whose queues are shown
    bool dragging_ = false;
    SDL_Point grab_{};  // cursor offset from the corner while dragging
    Button pressed_ = Button::None;
    SDL_Point pointer_{-1, -1};
    bool held_ = false;  // the scrollbar is
    const char* refusal_ = nullptr;
    bool close_requested_ = false;
};

}  // namespace opente::gameplay
