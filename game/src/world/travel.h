#pragma once

// How things travel over a region: the path search for each kind of network,
// the points a traveller heads for along a path, and its speed on a tile.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "data/types.h"
#include "world/region.h"

namespace opente::world {

/// What a transporter travels on.
enum class Network { Ground, Trail, Road, Rail, Canal, Deep };

/// The network a transporter's `path_type` names.
Network network_for(const std::string& path_type);

/// Whether a place of a building category (a depot or signpost) takes in
/// travellers on `network`.
bool accepts(const std::string& category, Network network);

struct Tile {
    int x = 0;
    int y = 0;
    bool operator==(const Tile& other) const { return x == other.x && y == other.y; }
    bool operator!=(const Tile& other) const { return !(*this == other); }
};

/// A map position in tiles; tile (i, j) covers [i, i+1).
struct Point {
    double x = 0;
    double y = 0;
};

inline Tile tile_of(double x, double y) { return {static_cast<int>(x), static_cast<int>(y)}; }

/// The direction, 0..7 (0 = north-west, then clockwise to 7 = west), of a step
/// of `dx`, `dy` tiles.
int map_direction(double dx, double dy);

/// The tiles from `start` (left out) to `goal` for a traveller on `network`;
/// empty if it is already there, nothing if there is no way.
std::optional<std::vector<Tile>> find_path(const Region& region, Network network, Tile start,
                                           Tile goal);

/// Whether a traveller on `network` can get from `start` to any of `targets`.
bool reaches_any(const Region& region, Network network, Tile start,
                 const std::vector<Tile>& targets);

/// The points to head for, in order, along a path from `find_path`. The last is
/// the middle of the goal tile.
std::vector<Point> waypoints(const Region& region, Network network, Tile start,
                             const std::vector<Tile>& path);

/// The percentages a traveller's abilities add to its speed; 0 for those it
/// does not have.
struct SpeedBonuses {
    int ground = 0;     // off every network
    int trail = 0;
    int canal = 0;      // canals, rivers and open sea
    int deep = 0;       // other water
    int animals = 0;    // for transporters drawn by animals
};

/// The speed, 0 to 100, of a transporter entering `tile` from `from`.
int tile_speed(const Region& region, const data::TransporterSpeed& speed, Network network,
               bool drawn_by_animals, const SpeedBonuses& bonuses, Tile from, Tile tile);

}  // namespace opente::world
