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

/// The window a click on a farm or mine opens: what it makes and how far along
/// the unit in hand is. See spec/ui.md "Resource window".
class ResourceWindow : public ui::Widget {
public:
    /// The building at tile `(x, y)` of a region. `anchor` is its place on the
    /// UI canvas; the window opens centred on it.
    ResourceWindow(const data::DataRegistry& registry, sim::GameSession& session,
                   render::SpriteCache& sprites, audio::AudioSystem& audio, int region, int x,
                   int y, SDL_Point anchor);

    void layout(ui::Rect canvas) override;  // keeps the window on the canvas
    void render(SDL_Renderer* renderer, ui::FontCache& fonts) const override;
    bool handle_event(const SDL_Event& e) override;
    bool wants_event_priority() const override { return dragging_; }
    int layer() const override { return 1; }

    int region() const { return region_; }
    int tile_x() const { return x_; }
    int tile_y() const { return y_; }
    /// Set by the close button, or when the building is gone.
    bool close_requested() const { return close_requested_ || !building(); }
    /// The hint for the thing at a point, "" if there is none.
    std::string hint(int x, int y) const;

private:
    const world::PlacedBuilding* building() const;
    /// The good it makes, "" if the episode has none for it.
    std::string commodity() const;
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
    bool dragging_ = false;
    SDL_Point grab_{};  // cursor offset from the corner while dragging
    bool closing_ = false;  // the close button is held
    bool close_requested_ = false;
};

}  // namespace opente::gameplay
