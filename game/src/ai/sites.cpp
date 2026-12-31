#include "ai/sites.h"

#include <algorithm>

#include "sim/travel.h"
#include "world/placement.h"

namespace opente::ai {

namespace {

/// The tiles round a building and under it, the nearest to `towards` first.
std::vector<world::Tile> around(const world::Region& region, const world::PlacedBuilding& b,
                                world::Tile towards) {
    std::vector<world::Tile> tiles;
    for (int y = b.y - 1; y <= b.y + b.height; ++y)
        for (int x = b.x - 1; x <= b.x + b.width; ++x)
            if (region.contains(x, y)) tiles.push_back({x, y});
    std::stable_sort(tiles.begin(), tiles.end(), [&](world::Tile a, world::Tile c) {
        return sim::distance_between(a, towards) < sim::distance_between(c, towards);
    });
    return tiles;
}

}  // namespace

std::string building_id(const sim::PlayerView& view, int region, const std::string& tag) {
    const std::string id = view.world().region(region).culture_set() + "." + tag;
    return view.registry().buildings().count(id) ? id : std::string();
}

std::optional<world::Tile> site_in_market(const sim::PlayerView& view, int region,
                                          const world::PlacedBuilding& market,
                                          const std::string& building, world::Tile near) {
    const world::Region& map = view.world().region(region);
    const auto type = view.registry().buildings().find(building);
    if (type == view.registry().buildings().end()) return std::nullopt;
    std::vector<world::Tile> tiles = world::radius_tiles(market);
    std::stable_sort(tiles.begin(), tiles.end(), [&](world::Tile a, world::Tile b) {
        return sim::distance_between(a, near) < sim::distance_between(b, near);
    });
    for (const world::Tile tile : tiles) {
        if (map.contains(tile.x, tile.y) &&
            !world::check_placement(map, view.registry().buildings(), type->second, tile.x,
                                    tile.y, view.money()))
            return tile;
    }
    return std::nullopt;
}

std::optional<PathPlan> plan_path(const sim::PlayerView& view, int region,
                                  const std::string& path_type,
                                  const world::PlacedBuilding& from,
                                  const world::PlacedBuilding& to) {
    const world::Region& map = view.world().region(region);
    const auto row = view.episode().path_prices.find(path_type);
    if (row == view.episode().path_prices.end()) return std::nullopt;
    world::PathwayPlan plan(map, path_type, row->second,
                            world::path_blockers(map, view.registry().buildings(), path_type));
    bool started = false;
    for (const world::Tile tile : around(map, from, to.centre()))
        if ((started = plan.add_point(tile.x, tile.y))) break;
    if (!started) return std::nullopt;

    const std::vector<world::Tile> goals = around(map, to, from.centre());
    // A long way is planned a stretch at a time, for as long as each stretch
    // ends nearer than any before it.
    const auto away = [&] {
        const auto [x, y] = plan.last_point();
        return sim::distance_between({x, y}, to.centre());
    };
    double nearest = away();
    for (bool nearer = true; nearer;) {
        nearer = false;
        for (const world::Tile goal : goals) {
            if (!plan.add_point(goal.x, goal.y)) continue;
            const auto [x, y] = plan.last_point();
            if (std::find(goals.begin(), goals.end(), world::Tile{x, y}) != goals.end())
                return PathPlan{plan.targets(), plan.price()};
            const double now = away();
            nearer = now < nearest;
            nearest = std::min(nearest, now);
            break;
        }
    }
    return std::nullopt;
}

}  // namespace opente::ai
