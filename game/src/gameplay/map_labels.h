#pragma once

#include <SDL.h>

#include <string>

#include "data/registry.h"
#include "gameplay/terrain_view.h"
#include "render/anchored_sprite.h"
#include "render/font_cache.h"

namespace opente::sim { class GameSession; }

namespace opente::gameplay {

/// The names written on the terrain view: of markets, of the regions that
/// signposts lead to, and of merchants. They keep their size at any zoom.
class MapLabels {
public:
    MapLabels(SDL_Renderer* renderer, const data::DataRegistry& registry,
              const sim::GameSession& session, render::AnchoredSpriteCache& sprites)
        : renderer_(renderer), registry_(&registry), session_(&session), sprites_(&sprites) {}

    /// Draws on the UI canvas, one unit of which is `ui_scale` screen pixels.
    void render(const TerrainView& view, render::FontCache& fonts, float ui_scale);

    void toggle_places() { places_visible_ = !places_visible_; }
    void toggle_merchants() { merchants_visible_ = !merchants_visible_; }

private:
    void render_places(const TerrainView& view, render::FontCache& fonts, float ui_scale);
    void render_merchants(const TerrainView& view, render::FontCache& fonts, float ui_scale);
    /// Writes `text` from a left edge and baseline, edged on both sides.
    void draw(const render::BitmapFont& font, const std::string& text, SDL_Point origin,
              SDL_Color color, SDL_Color edge) const;

    SDL_Renderer* renderer_;
    const data::DataRegistry* registry_;
    const sim::GameSession* session_;
    render::AnchoredSpriteCache* sprites_;
    bool places_visible_ = true;
    bool merchants_visible_ = true;
};

}  // namespace opente::gameplay
