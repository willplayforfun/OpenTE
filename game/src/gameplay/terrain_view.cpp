#include "gameplay/terrain_view.h"

#include <cmath>

#include "render/iso.h"
#include "sim/merchant.h"

namespace opente::gameplay {

render::Vec2 TerrainView::screen_position(double tx, double ty) const {
    return camera.tile_to_screen(static_cast<float>(tx), static_cast<float>(ty),
                                 terrain.sample_height(tx, ty));
}

world::Tile TerrainView::tile_at_altitude(SDL_Point screen, float altitude) const {
    const float wx = screen.x / camera.zoom + camera.world_pixel_offset.x;
    const float wy = screen.y / camera.zoom + camera.world_pixel_offset.y;
    // The ground is drawn higher by its altitude, which is undone here.
    const render::Vec2 tile =
        render::world_to_tile(wx, wy + altitude * render::kPixelsPerAltiUnit);
    return {static_cast<int>(std::floor(tile.x)), static_cast<int>(std::floor(tile.y))};
}

world::Tile TerrainView::tile_at(SDL_Point screen) const {
    // Pick as if the ground were flat, then again with the height of the tile
    // found until it stays the same, which takes 1-2 steps on smooth terrain.
    constexpr int kMaxSteps = 3;
    world::Tile tile = tile_at_altitude(screen, 0.0f);
    for (int i = 0; i < kMaxSteps; ++i) {
        const world::Tile next =
            tile_at_altitude(screen, terrain.sample_height(tile.x + 0.5, tile.y + 0.5));
        if (next == tile) break;
        tile = next;
    }
    return tile;
}

bool TerrainView::is_under(world::Tile tile, SDL_Point screen) const {
    return tile_at_altitude(screen, terrain.sample_height(tile.x, tile.y)) == tile;
}

const world::PlacedBuilding* TerrainView::building_at(SDL_Point screen) const {
    for (const world::PlacedBuilding& b : region.buildings())
        for (int ty = b.y; ty < b.y + b.height; ++ty)
            for (int tx = b.x; tx < b.x + b.width; ++tx)
                if (is_under({tx, ty}, screen)) return &b;
    return nullptr;
}

const world::SpecialPoint* TerrainView::signpost_at(SDL_Point screen) const {
    for (const world::SpecialPoint& sign : region.special_points())
        if (is_under(world::tile_of(sign.x, sign.y), screen)) return &sign;
    return nullptr;
}

const sim::Merchant* TerrainView::merchant_at(SDL_Point screen,
                                              const std::vector<sim::Merchant>& merchants) const {
    for (const sim::Merchant& m : merchants)
        if (m.region == region_index && !m.inside && is_under(m.tile, screen)) return &m;
    return nullptr;
}

}  // namespace opente::gameplay
