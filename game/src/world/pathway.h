#pragma once

// Planning a pathway under construction: route, legality, price and bridges. See
// spec/input.md "Pathway construction". No SDL, no registry.

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "data/types.h"
#include "world/region.h"

namespace opente::world {

/// Canals can only be dug in low ground.
bool too_high_for_canal(const Region& region, int x, int y);

class PathwayPlan {
public:
    using Tiles = std::unordered_map<int, TileConnectivity>;  // key: ty * width + tx

    /// `region` must outlive the plan. `blocked` is width * height flags marking
    /// tiles under buildings that block this network.
    PathwayPlan(const Region& region, const std::string& path_type,
                const data::PathPrices& prices, std::vector<bool> blocked);

    /// Adds the first waypoint, or a stretch from the last waypoint toward
    /// `(x, y)`. Returns false, changing nothing, if the tile cannot take a
    /// waypoint or no route leads there. A long stretch can stop short of the
    /// target: the new waypoint is `last_point()`.
    bool add_point(int x, int y);

    /// Drops waypoints (and their stretches) until at most `count` remain.
    void truncate(std::size_t count);

    const std::string& path_type() const { return path_type_; }
    std::size_t point_count() const { return states_.size(); }
    std::pair<int,int> last_point() const { return states_.back().point; }
    /// The tiles each point was asked for at. Adding them to a new plan in this
    /// order plans the same path.
    std::vector<Tile> targets() const;

    /// Total price of all stretches.
    int price() const { return states_.empty() ? 0 : states_.back().price; }

    /// Final connectivity of every tile the plan changes.
    const Tiles& tiles() const;

private:
    struct Step { Tile pos; int dir = -1; };  // dir: A* edge direction into pos
    struct State {
        std::pair<int,int> point;
        Tile target;  // where the point was asked for
        int price = 0;
        Tiles tiles;
        int prev_tile = -1;  // second-to-last tile of the last stretch
    };
    struct Bridge { std::uint8_t depth = 0xff, aux = 0; };

    TileConnectivity mask(const Tiles& t, int x, int y) const;
    bool terrain_allowed(int x, int y) const;
    bool blocked(int x, int y) const;
    bool can_hold_waypoint(const Tiles& t, int x, int y) const;

    bool find_route(const Tiles& t, Tile start, Tile goal, std::vector<Step>& route) const;
    void neighbours(const Tiles& t, const std::vector<Step>& chain, std::vector<Step>& out) const;
    bool crossing_ok(const Tiles& t, Tile cur, Tile next, int dir, int back_dir,
                     bool& jumped, Tile& landing) const;
    void bridge_search(const Tiles& t, Tile from, int dir, std::vector<Step>& out) const;
    void canal_neighbours(const Tiles& t, const std::vector<Step>& chain,
                          std::vector<Step>& out) const;
    bool canal_step_ok(const Tiles& t, Tile cur, Tile next, int dir, bool from_start) const;
    /// The neighbours that are not open sea, as connectivity bits.
    int land_sides(int x, int y) const;
    int step_cost(const std::vector<Step>& chain, const Step& next) const;
    void expand(const std::vector<Step>& route, std::vector<Tile>& path,
                std::vector<Bridge>& bridges) const;
    /// What laying this path over a tile costs, by what is already there.
    int tile_price(const TileConnectivity& c, Tile p) const;
    float lay(Tiles& t, const std::vector<Tile>& path, const std::vector<Bridge>& bridges,
              int prev_tile) const;
    float lay_canal(Tiles& t, const std::vector<Tile>& path, int prev_tile) const;
    void lay_canal_sides(Tiles& t, Tile p, int in, TileConnectivity& here) const;
    std::uint8_t deck_depth(Tile a, Tile b) const;

    const Region* region_;
    std::string path_type_;
    int type_;  // 0 trail, 1 road, 2 rail, 3 canal
    data::PathPrices prices_;
    std::vector<bool> blocked_;
    std::vector<State> states_;
    Tiles empty_;
};

}  // namespace opente::world
