#pragma once

// A family's merchants. No SDL; see gameplay/ for how they are shown.

#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "world/region.h"

namespace opente::sim {

struct Merchant {
    std::string name;
    int owner = 0;              // the family's `play` record number
    int roster_index = 0;       // place in the episode's list of merchants
    std::string transporter;    // key into the transporters table
    std::uint32_t abilities = 0;  // one bit per ability index
    int region = 0;             // index in the world
    double x = 0;               // map position in tiles
    double y = 0;
    int direction = 0;          // 0 = north-west, then clockwise to 7 = west
    int frame = 0;              // of the walk cycle
};

struct TilePos {
    int x = 0;
    int y = 0;
};

/// The direction, 0..7, of a step of `dx`, `dy` tiles.
int map_direction(double dx, double dy);

/// A tile beside `building` for a merchant of `region_index` to stand on, drawn
/// at random from the best kind available: clear ground, else ground with a
/// decoration or merchant on it, else another building's. Nothing if no tile
/// round the building will do.
std::optional<TilePos> tile_beside(const world::Region& region, int region_index,
                                   const world::PlacedBuilding& building,
                                   const std::vector<Merchant>& merchants,
                                   std::mt19937& random);

}  // namespace opente::sim
