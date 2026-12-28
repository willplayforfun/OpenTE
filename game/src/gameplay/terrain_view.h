#pragma once

#include <SDL.h>

#include <vector>

#include "render/camera.h"
#include "render/terrain_renderer.h"
#include "world/region.h"

namespace opente::sim { struct Merchant; }

namespace opente::gameplay {

/// A region as the camera shows it: where its tiles are on screen, and what is
/// at a point of the screen. Made afresh whenever it is needed.
struct TerrainView {
    const world::Region& region;
    int region_index = 0;  // in the world
    const render::TerrainRenderer& terrain;
    const render::Camera& camera;

    /// Where a map position is on screen, on the surface of the ground.
    render::Vec2 screen_position(double tx, double ty) const;

    // What is drawn at a screen position; null if it is not over any.

    /// The tile there, which may lie off the map.
    world::Tile tile_at(SDL_Point screen) const;
    const world::PlacedBuilding* building_at(SDL_Point screen) const;
    const world::SpecialPoint* signpost_at(SDL_Point screen) const;
    /// Merchants inside a building cannot be pointed at.
    const sim::Merchant* merchant_at(SDL_Point screen,
                                     const std::vector<sim::Merchant>& merchants) const;

private:
    /// The tile at a screen position if all the ground were at `altitude`.
    world::Tile tile_at_altitude(SDL_Point screen, float altitude) const;
    /// Whether a tile, at its own height, is under a screen position.
    bool is_under(world::Tile tile, SDL_Point screen) const;
};

}  // namespace opente::gameplay
