#pragma once

// Where a building may be placed, and where buildings stop paths. See
// spec/input.md "Building placement" and "Pathway construction".

#include <map>
#include <string>
#include <vector>

#include "data/types.h"
#include "world/region.h"

namespace opente::world {

using BuildingTable = std::map<std::string, data::Building>;

/// The tiles a building of `type` at `(x, y)` would take up.
PlacedBuilding make_placed(const std::string& id, const data::Building& type, int x, int y);

/// Which way a building of `type` at `(x, y)` faces, 0-3 for north, east, south
/// and west: a building that stands in water turns to the sea beside it, or else
/// to the canal. Everything else faces 0.
int facing(const Region& region, const data::Building& type, int x, int y);

/// Returns nullptr if `type` may be built at `(x, y)` with `money` in hand,
/// else the `uist.mess.<code>` key of the first failing check.
const char* check_placement(const Region& region, const BuildingTable& table,
                            const data::Building& type, int x, int y, int money);

/// As `check_placement` for a resource building, which no one buys: only the
/// ground must be free and suitable, inside a market's radius or not.
const char* check_spawn(const Region& region, const BuildingTable& table,
                        const data::Building& type, int x, int y);

/// Whether a building of `type` can appear by itself at `(x, y)`: every tile
/// must suit it and hold no path, signpost or building, dwellings included.
/// Decoration does not count.
bool site_clear(const Region& region, const data::Building& type, int x, int y);

/// Dwellings give way to whatever is built over them.
bool is_dwelling(const BuildingTable& table, const PlacedBuilding& b);

/// Whether two markets are too close for one to grow: their centres lie within
/// the sum of their radii.
bool markets_within_reach(const PlacedBuilding& a, const PlacedBuilding& b);

/// Whether a tile lies in `market`'s radius.
bool in_radius(const PlacedBuilding& market, Tile tile);

/// Every tile of `market`'s radius, row by row, those off the map included.
std::vector<Tile> radius_tiles(const PlacedBuilding& market);

/// Whether any tile of `b` lies in `market`'s radius.
bool in_market(const PlacedBuilding& market, const PlacedBuilding& b);

/// Marks the tiles (`y * width + x`) that a path of type `path_type` cannot enter
/// because of the building or signpost there, as `PathwayPlan` takes them.
std::vector<bool> path_blockers(const Region& region, const BuildingTable& table,
                                const std::string& path_type);

}  // namespace opente::world
