#pragma once

// The Episode Map: the episode's painted map with a button on each region.

#include <SDL.h>

#include <string>

#include "data/registry.h"
#include "render/font_cache.h"
#include "render/sprite_cache.h"
#include "sim/game_session.h"
#include "ui/widget.h"

namespace opente::gameplay {

/// Authored for a 1024×768 screen with the HUD bars hidden. On a larger UI
/// canvas the screen is centred.
class EpisodeMapView {
public:
    EpisodeMapView(const data::DataRegistry& registry, render::SpriteCache& sprites)
        : registry_(&registry), sprites_(&sprites) {}

    void set_episode(const std::string& episode_id) { episode_id_ = episode_id; }
    void on_mouse_move(int x, int y) { mouse_x_ = x; mouse_y_ = y; }
    /// Index (in the episode's region list) of the region button at (x, y),
    /// or -1.
    int region_at(int x, int y) const;
    void render(SDL_Renderer* renderer, render::FontCache& fonts,
                const sim::GameSession& session, int canvas_w, int canvas_h);

private:
    ui::Rect screen(int x, int y, int w, int h) const {
        return {origin_x_ + x, origin_y_ + y, w, h};
    }
    ui::Rect region_button(const data::EpisodeRegion& region) const;
    void render_panel(SDL_Renderer* renderer, const ui::Rect& panel);
    void render_victory(SDL_Renderer* renderer, render::FontCache& fonts);
    void render_scores(SDL_Renderer* renderer, render::FontCache& fonts,
                       const sim::GameSession& session);
    void render_rows(SDL_Renderer* renderer, render::BitmapFont* font,
                     const sim::GameSession& session, const ui::Rect& panel);

    const data::DataRegistry* registry_;
    render::SpriteCache* sprites_;
    std::string episode_id_;
    int origin_x_ = 0;
    int origin_y_ = 0;
    int mouse_x_ = -1;
    int mouse_y_ = -1;
};

}  // namespace opente::gameplay
