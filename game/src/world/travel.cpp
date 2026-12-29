#include "world/travel.h"

#include <algorithm>
#include <cmath>
#include <queue>

namespace opente::world {

namespace {

// A step counts as straight if one axis is this many times the other.
constexpr double kStraightRatio = 2.414;

/// Whether a connectivity byte has the bit of a direction.
bool links(std::uint8_t mask, int dir) { return (mask & (1u << dir)) != 0; }

/// The direction from one tile to another next to it.
int direction_between(Tile from, Tile to) { return map_direction(to.x - from.x, to.y - from.y); }

bool sea(const Region& r, Tile t) { return r.is_open_sea(t.x, t.y); }

/// Whether a traveller may step from `from` to the tile `to` beside it.
bool can_step(const Region& r, Network network, Tile from, Tile to, int dir, bool from_start,
              bool to_goal) {
    const TileConnectivity& here = r.connectivity_at(from.x, from.y);
    const TileConnectivity& there = r.connectivity_at(to.x, to.y);
    switch (network) {
        case Network::Ground:
            return open_ground(r, to) || links(here.trail, dir) || links(here.road, dir);
        case Network::Trail:
            return is_cardinal(dir) && (links(here.trail, dir) || links(here.road, dir));
        case Network::Road:
            return is_cardinal(dir) && links(here.road, dir);
        case Network::Rail:
            return is_cardinal(dir) && links(here.rail, dir);
        case Network::Canal: {
            const bool into_goal = to_goal && is_cardinal(dir);
            if (sea(r, from))
                return sea(r, to) || (r.is_water(to.x, to.y) && there.canal) || into_goal;
            return (r.is_water(from.x, from.y) && sea(r, to)) ||
                   links(there.canal, opposite(dir)) ||
                   (from_start && is_cardinal(dir) && there.canal) || into_goal;
        }
        case Network::Deep:
            return is_sea_page(r.terrain_page(to.x, to.y)) || to_goal;
    }
    return false;
}

struct Node {
    int parent = -1;  // tile index
    int arrived = -1;  // direction of the step onto it
    int cost = 0;
    bool seen = false;
    bool open = false;
    unsigned order = 0;  // when it was last put on the open list
};

int step_cost(const Region& r, Network network, Tile from, int arrived, int dir) {
    // How far the step turns: 4 straight on, 2 or 6 a right angle.
    const int turn = (opposite(arrived) - dir + 8) & 7;
    switch (network) {
        case Network::Ground: {
            if (arrived < 0) return 0;
            const TileConnectivity& c = r.connectivity_at(from.x, from.y);
            int cost = is_cardinal(dir) ? 3000 : 4500;
            if (is_cardinal(dir) && (c.road || c.trail) && (turn == 2 || turn == 4 || turn == 6))
                cost = c.road ? 707 : 1414;
            return r.building_at(from.x, from.y) ? cost * 3 : cost;
        }
        case Network::Trail:
        case Network::Road:
        case Network::Rail:
            // Turning is cheaper than going straight on.
            if (arrived < 0) return 0;
            return turn == 4 ? 1000 : (turn == 2 || turn == 6) ? 707 : 0;
        case Network::Canal:
        case Network::Deep:
            return is_cardinal(dir) ? 1000 : 1414;
    }
    return 0;
}

}  // namespace

Network network_for(const std::string& path_type) {
    if (path_type == "trai") return Network::Trail;
    if (path_type == "road") return Network::Road;
    if (path_type == "rail") return Network::Rail;
    if (path_type == "cana") return Network::Canal;
    if (path_type == "deep") return Network::Deep;
    return Network::Ground;
}

bool accepts(const std::string& category, Network network) {
    if (category == "rail") return network == Network::Rail;
    if (category == "cana") return network == Network::Canal;
    if (category == "deep") return network == Network::Deep;
    if (network == Network::Ground) return true;
    if (category == "trai") return network == Network::Trail;
    if (category == "road") return network == Network::Trail || network == Network::Road;
    return false;
}

bool open_ground(const Region& region, Tile tile) {
    if (!is_level_page(region.terrain_page(tile.x, tile.y))) return false;
    // A river cannot be waded where it meets the sea.
    return !region.is_water(tile.x, tile.y) || !region.sea_beside(tile.x, tile.y);
}

int map_direction(double dx, double dy) {
    const double ax = std::abs(dx), ay = std::abs(dy);
    if (ax > ay * kStraightRatio) return dx > 0 ? 3 : 7;
    if (ay > ax * kStraightRatio) return dy > 0 ? 5 : 1;
    if (dx > 0) return dy > 0 ? 4 : 2;
    return dy > 0 ? 6 : 0;
}

std::optional<std::vector<Tile>> find_path(const Region& region, Network network, Tile start,
                                           Tile goal) {
    if (!region.contains(start.x, start.y) || !region.contains(goal.x, goal.y))
        return std::nullopt;
    if (start == goal) return std::vector<Tile>{};

    const int width = region.width();
    const auto index = [width](Tile t) { return t.y * width + t.x; };
    const auto estimate = [goal](Tile t) {
        return 1000 * std::max(std::abs(t.x - goal.x), std::abs(t.y - goal.y));
    };

    struct Entry {
        int total;
        unsigned order;
        int tile;
        bool operator<(const Entry& other) const {
            // Cheapest first; of equals, the one opened last.
            return total != other.total ? total > other.total : order < other.order;
        }
    };
    std::vector<Node> nodes(static_cast<std::size_t>(width) * region.height());
    std::priority_queue<Entry> open;
    unsigned opened = 0;

    Node& first = nodes[static_cast<std::size_t>(index(start))];
    first.seen = first.open = true;
    open.push({estimate(start), first.order, index(start)});

    while (!open.empty()) {
        const Entry entry = open.top();
        open.pop();
        Node& node = nodes[static_cast<std::size_t>(entry.tile)];
        const Tile at{entry.tile % width, entry.tile / width};
        if (!node.open || node.order != entry.order || node.cost + estimate(at) != entry.total)
            continue;  // superseded
        node.open = false;

        if (at == goal) {
            std::vector<Tile> path;
            for (int i = entry.tile; i != index(start); i = nodes[static_cast<std::size_t>(i)].parent)
                path.push_back({i % width, i / width});
            std::reverse(path.begin(), path.end());
            return path;
        }

        for (int dir = 0; dir < 8; ++dir) {
            const Tile next{at.x + kDx[dir], at.y + kDy[dir]};
            if (!region.contains(next.x, next.y) ||
                !can_step(region, network, at, next, dir, at == start, next == goal))
                continue;
            const int cost = node.cost + step_cost(region, network, at, node.arrived, dir);
            Node& found = nodes[static_cast<std::size_t>(index(next))];
            if (found.seen && cost >= found.cost) continue;
            if (!found.open) found.order = ++opened;
            found.seen = found.open = true;
            found.parent = entry.tile;
            found.arrived = dir;
            found.cost = cost;
            open.push({cost + estimate(next), found.order, index(next)});
        }
    }
    return std::nullopt;
}

bool reaches_any(const Region& region, Network network, Tile start,
                 const std::vector<Tile>& targets) {
    const int width = region.width();
    std::vector<bool> seen(static_cast<std::size_t>(width) * region.height());
    std::vector<Tile> frontier{start};
    seen[static_cast<std::size_t>(start.y * width + start.x)] = true;
    while (!frontier.empty()) {
        const Tile at = frontier.back();
        frontier.pop_back();
        for (int dir = 0; dir < 8; ++dir) {
            const Tile next{at.x + kDx[dir], at.y + kDy[dir]};
            if (!region.contains(next.x, next.y)) continue;
            const bool target =
                std::find(targets.begin(), targets.end(), next) != targets.end();
            if (!can_step(region, network, at, next, dir, at == start, target)) continue;
            if (target) return true;
            const std::size_t i = static_cast<std::size_t>(next.y * width + next.x);
            if (seen[i]) continue;
            seen[i] = true;
            frontier.push_back(next);
        }
    }
    return false;
}

std::vector<bool> reached(const Region& region, Network network, Tile start,
                          const std::vector<Tile>& targets) {
    const int width = region.width();
    std::vector<bool> found(targets.size());
    for (std::size_t t = 0; t < targets.size(); ++t) found[t] = targets[t] == start;
    std::vector<bool> seen(static_cast<std::size_t>(width) * region.height());
    std::vector<Tile> frontier{start};
    seen[static_cast<std::size_t>(start.y * width + start.x)] = true;
    while (!frontier.empty()) {
        const Tile at = frontier.back();
        frontier.pop_back();
        for (int dir = 0; dir < 8; ++dir) {
            const Tile next{at.x + kDx[dir], at.y + kDy[dir]};
            if (!region.contains(next.x, next.y)) continue;
            // A goal may be stepped onto where the way does not go on.
            for (std::size_t t = 0; t < targets.size(); ++t)
                if (!found[t] && targets[t] == next &&
                    can_step(region, network, at, next, dir, at == start, true))
                    found[t] = true;
            const std::size_t i = static_cast<std::size_t>(next.y * width + next.x);
            if (seen[i] || !can_step(region, network, at, next, dir, at == start, false))
                continue;
            seen[i] = true;
            frontier.push_back(next);
        }
    }
    return found;
}

std::vector<Point> waypoints(const Region& region, Network network, Tile start,
                             const std::vector<Tile>& path) {
    std::vector<Point> points;  // goal first
    int heading = -1;           // from the newest point to the one after it
    const auto add = [&](Point point) {
        if (!points.empty()) {
            Point& after = points.back();
            const int direction = map_direction(after.x - point.x, after.y - point.y);
            // A point on a straight run takes the place of the one after it.
            if (direction == heading) {
                after = point;
                return;
            }
            heading = direction;
        }
        points.push_back(point);
    };

    if (path.empty()) return {{start.x + 0.5, start.y + 0.5}};
    add({path.back().x + 0.5, path.back().y + 0.5});
    for (std::size_t i = path.size() - 1; i-- > 0;) {
        const Tile at = path[i];
        Point point{at.x + 0.5, at.y + 0.5};
        // Where the way on follows a path, head for that edge of the tile.
        const int dir = direction_between(at, path[i + 1]);
        const TileConnectivity& c = region.connectivity_at(at.x, at.y);
        const bool on_path =
            network == Network::Rail ? links(c.rail, dir)
            : network == Network::Canal || network == Network::Deep
                ? false
                : links(c.road, dir) || links(c.trail, dir);
        if (is_cardinal(dir) && on_path) {
            point.x += kDx[dir] * 0.5;
            point.y += kDy[dir] * 0.5;
        }
        add(point);
    }
    std::reverse(points.begin(), points.end());
    return points;
}

int tile_speed(const Region& region, const data::TransporterSpeed& speed, Network network,
               bool drawn_by_animals, const SpeedBonuses& bonuses, Tile from, Tile tile) {
    const auto with = [](int base, int percent) { return base + base * percent / 100; };
    const TileConnectivity& c = region.connectivity_at(tile.x, tile.y);
    // Linked towards where the traveller came from, or at all if it did not move.
    const auto linked = [&](std::uint8_t mask) {
        return tile == from ? mask != 0 : links(mask, direction_between(tile, from));
    };

    int result = 0;
    if (network == Network::Canal || network == Network::Deep) {
        if (c.canal || sea(region, tile) || region.is_water(tile.x, tile.y))
            result = with(speed.cana, bonuses.canal);
        else
            result = with(speed.deep, bonuses.deep);
    } else {
        if (linked(c.rail) && speed.rail > 0)
            result = speed.rail;
        else if (linked(c.road) && speed.road > 0)
            result = speed.road;
        else if (linked(c.trail) && speed.trai > 0)
            result = with(speed.trai, bonuses.trail);
        else if (is_desert_page(region.terrain_page(tile.x, tile.y)))
            result = speed.dese;
        else
            result = with(speed.none, bonuses.ground);
    }
    if (drawn_by_animals) result = with(result, bonuses.animals);
    return std::min(result, 100);
}

}  // namespace opente::world
