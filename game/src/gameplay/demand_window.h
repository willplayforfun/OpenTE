#pragma once

#include <SDL.h>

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

/// The window a click on a demand building or dwelling opens: the goods it asks
/// for and how much of each, and the guards it allows. See spec/ui.md "Demand
/// window".
class DemandWindow : public ui::Widget {
public:
    /// The building at tile `(x, y)` of a region. `anchor` is its place on the
    /// UI canvas; the window opens centred on it.
    DemandWindow(const data::DataRegistry& registry, sim::GameSession& session,
                 render::SpriteCache& sprites, audio::AudioSystem& audio, int region, int x,
                 int y, SDL_Point anchor);

    void layout(ui::Rect canvas) override;  // sizes the window and keeps it on the canvas
    void render(SDL_Renderer* renderer, ui::FontCache& fonts) const override;
    bool handle_event(const SDL_Event& e) override;
    // While something is held it sees events first, so another window under the
    // cursor can't swallow the button release.
    bool wants_event_priority() const override { return dragging_ || scrolling_; }
    int layer() const override { return 1; }

    /// Once a frame.
    void update(float dt);

    int region() const { return region_; }
    int tile_x() const { return x_; }
    int tile_y() const { return y_; }
    /// Set by the close button, or when the building is gone.
    bool close_requested() const { return close_requested_ || !building(); }
    /// The hint for the thing at a point, "" if there is none.
    std::string hint(int x, int y) const;

private:
    const world::PlacedBuilding* building() const;
    std::vector<sim::DemandRow> rows() const;
    /// The text under the list, "" if there is none.
    std::string footer() const;
    ui::Rect at(int x, int y, int w, int h) const;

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
    bool dragging_ = false;
    bool scrolling_ = false;  // the scrollbar is held
    SDL_Point grab_{};  // cursor offset from the corner while dragging
    bool closing_ = false;  // the close button is held
    bool close_requested_ = false;
};

}  // namespace opente::gameplay
