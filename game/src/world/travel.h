#pragma once

// How things travel over a region: the path search for each kind of network,
// the points a traveller heads for along a path, and its speed on a tile.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "data/types.h"
#include "world/region.h"
#include "world/tile.h"

namespace opente::world {

/// What a transporter travels on.
enum class Network { Ground, Trail, Road, Rail, Canal, Deep };

/// The network a transporter's `path_type` names.
Network network_for(const std::string& path_type);

/// Whether a place of a building category (a depot or signpost) takes in
/// travellers on `network`.
bool accepts(const std::string& category, Network network);

/// The direction (see world/tile.h) of a step of `dx`, `dy` tiles.
int map_direction(double dx, double dy);

/// Whether a traveller off any path may walk onto this tile from anywhere.
bool open_ground(const Region& region, Tile tile);

/// The tiles from `start` (left out) to `goal` for a traveller on `network`;
/// empty if it is already there, nothing if there is no way.
std::optional<std::vector<Tile>> find_path(const Region& region, Network network, Tile start,
                                           Tile goal);

/// Whether a traveller on `network` can get from `start` to any of `targets`.
bool reaches_any(const Region& region, Network network, Tile start,
                 const std::vector<Tile>& targets);

/// Which of `targets` a traveller on `network` can get to from `start`.
std::vector<bool> reached(const Region& region, Network network, Tile start,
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
