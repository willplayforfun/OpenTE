#pragma once

// The Region Map: the whole region drawn small in flat colours, with the four
// map keys in its corners.

#include <SDL.h>

#include <optional>
#include <set>
#include <string>
#include <vector>

#include "data/registry.h"
#include "render/font_cache.h"
#include "render/sprite_cache.h"
#include "render/terrain_renderer.h"
#include "ui/widget.h"
#include "world/world.h"

namespace opente::gameplay {

class RegionMapView {
public:
    struct Tile {
        int x = 0;
        int y = 0;
    };

    RegionMapView(const data::DataRegistry& registry, render::SpriteCache& sprites)
        : registry_(&registry), sprites_(&sprites) {}

    /// Restores every key to its opening state. Call when the map is opened.
    void reset();
    void toggle_labels() { labels_visible_ = !labels_visible_; }

    /// `area` is the part of the UI canvas between the HUD bars.
    void render(SDL_Renderer* renderer, render::FontCache& fonts,
                const world::World& world, int region_index,
                const render::TerrainRenderer& terrain, const ui::Rect& area);

    /// Handles a click on a map key. Returns false if (x, y) is not on one.
    bool click_keys(const world::Region& region, const ui::Rect& area,
                    int x, int y, bool right_button);
    /// The hint for whatever key control is at (x, y), or "".
    std::string hint(const world::Region& region, const ui::Rect& area,
                     int x, int y) const;
    /// Whether a map key is over (x, y).
    bool on_key(const world::Region& region, const ui::Rect& area, int x, int y) const;
    /// The tile drawn at (x, y), if any.
    std::optional<Tile> tile_at(const world::Region& region,
                                const render::TerrainRenderer& terrain,
                                const ui::Rect& area, int x, int y) const;

    /// Where a tile's top corner is drawn, on the UI canvas.
    SDL_Point position_of(const world::Region& region, const render::TerrainRenderer& terrain,
                          const ui::Rect& area, int col, int row) const;

private:
    struct Row {
        std::string id;  // building id
        std::string name;
        int count = 0;
    };
    struct Key {
        int corner = 0;  // 0 Demand, 1 Resource, 2 Production, 3 Depot
        ui::Rect panel;
        std::vector<Row> rows;  // empty while collapsed
    };
    struct Projection {
        float zoom = 1.0f;
        float x = 0.0f;  // screen position of world (0, 0)
        float y = 0.0f;
    };

    /// The part of `area` the background fills: its own shape, as large as fits.
    static ui::Rect frame(const ui::Rect& area);
    static Projection projection(const world::Region& region, const ui::Rect& area);
    /// Where a grid vertex is drawn.
    static SDL_FPoint project(const Projection& p, const world::Region& region,
                              const render::TerrainRenderer& terrain, int col, int row);
    std::vector<Key> layout_keys(const world::Region& region, const ui::Rect& area) const;
    void render_map(SDL_Renderer* renderer, const world::Region& region,
                    const render::TerrainRenderer& terrain, const ui::Rect& area) const;
    void render_labels(SDL_Renderer* renderer, render::FontCache& fonts,
                       const world::World& world, int region_index,
                       const render::TerrainRenderer& terrain, const ui::Rect& area) const;
    void render_keys(SDL_Renderer* renderer, render::FontCache& fonts,
                     const world::Region& region, const ui::Rect& area) const;
    /// Every building type listed by any key in this region.
    std::set<std::string> listed_ids(const world::Region& region) const;
    void focus(const world::Region& region, const std::set<std::string>& shown);

    const data::DataRegistry* registry_;
    render::SpriteCache* sprites_;
    std::set<std::string> hidden_;  // building ids switched off in the keys
    bool collapsed_ = false;
    bool labels_visible_ = true;
};

}  // namespace opente::gameplay
