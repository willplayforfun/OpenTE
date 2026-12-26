#pragma once

// Construction-mode pathway planning: route, legality, price and auto-bridging.
// Port of the original's builder; see documentation/extracted/
// pathway-construction-re.md in the RE project. No SDL, no registry.
//
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "world/region.h"

namespace opente::world {

/// One row of the episode's `path.<type>` table: the price per tile of laying
/// this network over each thing that can already be on the tile.
struct PathPrices {
    int none = 0, trai = 0, road = 0, rail = 0, cana = 0, wate = 0;
};

class PathwayPlan {
public:
    using Tiles = std::unordered_map<int, TileConnectivity>;  // key: ty * width + tx

    /// `region` must outlive the plan. `blocked` is width * height flags marking
    /// tiles under buildings that block this network.
    PathwayPlan(const Region& region, const std::string& path_type,
                const PathPrices& prices, std::vector<bool> blocked);

    /// Adds the first waypoint, or a stretch from the last waypoint toward
    /// `(x, y)`. Returns false, changing nothing, if the tile cannot take a
    /// waypoint or no route leads there. A long stretch can stop short of the
    /// target: the new waypoint is `last_point()`.
    bool add_point(int x, int y);

    /// Drops waypoints (and their stretches) until at most `count` remain.
    void truncate(std::size_t count);

    std::size_t point_count() const { return states_.size(); }
    std::pair<int,int> last_point() const { return states_.back().point; }

    /// Total price of all stretches.
    int price() const { return states_.empty() ? 0 : states_.back().price; }

    /// Final connectivity of every tile the plan changes.
    const Tiles& tiles() const;

private:
    struct Pos { int x = 0, y = 0; };
    struct Step { Pos pos; int dir = -1; };  // dir: A* edge direction into pos
    struct State {
        std::pair<int,int> point;
        int price = 0;
        Tiles tiles;
        int prev_tile = -1;  // second-to-last tile of the last stretch
    };
    struct Bridge { std::uint8_t depth = 0xff, aux = 0; };

    TileConnectivity mask(const Tiles& t, int x, int y) const;
    bool in_bounds(int x, int y) const;
    bool terrain_allowed(int x, int y) const;
    bool water_flag(int x, int y) const;
    bool blocked(int x, int y) const;
    bool can_hold_waypoint(const Tiles& t, int x, int y) const;

    bool find_route(const Tiles& t, Pos start, Pos goal, std::vector<Step>& route) const;
    void neighbours(const Tiles& t, const std::vector<Step>& chain, std::vector<Step>& out) const;
    bool crossing_ok(const Tiles& t, Pos cur, Pos next, int dir, int back_dir,
                     bool& jumped, Pos& landing) const;
    void bridge_search(const Tiles& t, Pos from, int dir, std::vector<Step>& out) const;
    void canal_neighbours(const Tiles& t, const std::vector<Step>& chain,
                          std::vector<Step>& out) const;
    bool canal_step_ok(const Tiles& t, Pos cur, Pos next, int dir, bool from_start) const;
    int open_sea_sides(int x, int y) const;  // bits of the non-sea neighbours
    int step_cost(const std::vector<Step>& chain, const Step& next) const;
    void expand(const std::vector<Step>& route, std::vector<Pos>& path,
                std::vector<Bridge>& bridges) const;
    float lay(Tiles& t, const std::vector<Pos>& path, const std::vector<Bridge>& bridges,
              int prev_tile) const;
    float lay_canal(Tiles& t, const std::vector<Pos>& path, int prev_tile) const;
    void lay_canal_sides(Tiles& t, Pos p, int in, TileConnectivity& here) const;
    std::uint8_t deck_depth(Pos a, Pos b) const;

    const Region* region_;
    std::string path_type_;
    int type_;  // 0 trail, 1 road, 2 rail, 3 canal
    PathPrices prices_;
    std::vector<bool> blocked_;
    std::vector<State> states_;
    Tiles empty_;
};

}  // namespace opente::world
