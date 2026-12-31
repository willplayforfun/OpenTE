#include "sim/travel.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <optional>
#include <set>
#include <vector>

#include "sim/abilities.h"

namespace opente::sim {

namespace {

world::Network network_of(const TravelMap& map, const Merchant& m) {
    return network_of(map, m.transporter);
}

int speed_on(const TravelMap& map, const Merchant& m, world::Tile from, world::Tile tile) {
    const data::Transporter& type = map.registry.transporter(m.transporter);
    const data::TransporterEpisodeStats* stats = type.in_episode(map.episode);
    if (!stats) return 0;
    const auto bonus = [&](int ability) {
        return ability_bonus(map.registry, m, ability);
    };
    const world::SpeedBonuses bonuses{bonus(kPathfinding), bonus(kPioneering),
                                      bonus(kRiverPilot), bonus(kSeamanship),
                                      bonus(kAnimalHusbandry)};
    return world::tile_speed(map.world.region(m.region), stats->speed, network_of(map, m),
                             type.drawn_by_animals, bonuses, from, tile);
}

// --- Places -------------------------------------------------------------

/// The market, depot or signpost on a tile that takes in this network, if any.
/// A headquarters is not one: merchants only start inside it.
std::optional<Stay> place_at(const TravelMap& map, int region, world::Tile tile,
                             world::Network network) {
    const world::Region& r = map.world.region(region);
    const world::SpecialPoint* sign = r.signpost_at(tile.x, tile.y);
    if (sign && world::accepts(signpost_category(map, *sign), network))
        return Stay{tile.x, tile.y, 1, 1, sign->id};
    // Not `building_at`: the buildings a map starts with can overlap.
    for (const world::PlacedBuilding& b : r.buildings()) {
        if (!b.covers(tile.x, tile.y)) continue;
        const auto type = map.registry.buildings().find(b.id);
        if (type == map.registry.buildings().end()) continue;
        const data::Building& building = type->second;
        const bool market = building.type == "mark" && network == world::Network::Ground;
        const bool depot = building.is_depot() && world::accepts(building.category, network);
        if (market || depot) return Stay{b.x, b.y, b.width, b.height, {}};
    }
    return std::nullopt;
}

/// The tiles of every market, depot and signpost of a region but `except`.
std::vector<world::Tile> place_tiles(const TravelMap& map, int region, world::Tile except) {
    const world::Region& r = map.world.region(region);
    std::vector<world::Tile> tiles;
    for (const world::SpecialPoint& sign : r.special_points()) {
        const world::Tile tile = world::tile_of(sign.x, sign.y);
        if (tile != except) tiles.push_back(tile);
    }
    for (const world::PlacedBuilding& b : r.buildings()) {
        const auto type = map.registry.buildings().find(b.id);
        if (type == map.registry.buildings().end()) continue;
        if (type->second.type != "mark" && type->second.type != "bdep") continue;
        for (int y = b.y; y < b.y + b.height; ++y)
            for (int x = b.x; x < b.x + b.width; ++x) tiles.push_back({x, y});
    }
    return tiles;
}

// --- Crossing between regions ----------------------------------------------

/// A signpost and the one it leads to.
struct Crossing {
    std::string id;
    int region = 0;
    world::Tile tile;
    int mate_region = 0;
    world::Tile mate_tile;
    int distance = 0;
};

/// The signposts of a region that take in this network and can be walked to
/// from `from`.
std::vector<Crossing> crossings_from(const TravelMap& map, int region, world::Tile from,
                                     world::Network network) {
    const auto& signs = map.registry.episode(map.episode).signs;
    std::vector<Crossing> found;
    for (const world::SpecialPoint& point : map.world.region(region).special_points()) {
        const auto sign = signs.find(point.id);
        if (sign == signs.end() || !world::accepts(signpost_category(map, point), network))
            continue;
        const std::optional<world::World::SignpostPlace> mate =
            map.world.find_signpost(sign->second.mate);
        if (!mate) continue;
        const world::Tile tile = world::tile_of(point.x, point.y);
        if (tile != from &&
            !world::reaches_any(map.world.region(region), network, from, {tile}))
            continue;
        found.push_back({point.id, region, tile, mate->region,
                         world::tile_of(mate->point->x, mate->point->y), sign->second.distance});
    }
    return found;
}

/// The fewest crossings that lead to `target` when the first is `first`; -1 if
/// none do.
int crossings_needed(const TravelMap& map, const Crossing& first, int target,
                     world::Network network) {
    std::deque<std::pair<Crossing, int>> frontier{{first, 1}};
    std::set<std::string> seen{first.id};
    while (!frontier.empty()) {
        const auto [at, count] = frontier.front();
        frontier.pop_front();
        if (at.mate_region == target) return count;
        for (const Crossing& next :
             crossings_from(map, at.mate_region, at.mate_tile, network)) {
            if (next.tile == at.mate_tile || !seen.insert(next.id).second) continue;
            frontier.emplace_back(next, count + 1);
        }
    }
    return -1;
}

/// The signpost to head for on the way to another region.
std::optional<Crossing> pick_crossing(const TravelMap& map, const Merchant& m) {
    const world::Network network = network_of(map, m);
    const Destination& target = *m.destination;
    std::optional<Crossing> best;
    int fewest = 0;
    const auto whole_way = [&](const Crossing& c) {
        return distance_between(m.tile, c.tile) + distance_between(c.mate_tile, target.tile) +
               c.distance;
    };
    for (const Crossing& c : crossings_from(map, m.region, m.tile, network)) {
        const int count = crossings_needed(map, c, target.region, network);
        if (count < 0) continue;
        // The other side must lead somewhere.
        std::vector<world::Tile> onward = place_tiles(map, c.mate_region, c.mate_tile);
        const bool there = c.mate_region == target.region;
        if (there) onward.push_back(target.tile);
        if (!(there && c.mate_tile == target.tile) &&
            !world::reaches_any(map.world.region(c.mate_region), network, c.mate_tile, onward))
            continue;
        const bool nearer = best && count == fewest && c.mate_region == target.region &&
                            best->mate_region == target.region &&
                            whole_way(c) < whole_way(*best);
        if (!best || count < fewest || nearer) {
            best = c;
            fewest = count;
        }
    }
    return best;
}

// --- Walking -----------------------------------------------------------------

bool walking(const Merchant& m) { return m.next_point < m.path.size(); }

void stop(Merchant& m) {
    m.path.clear();
    m.next_point = 0;
    m.steps_left = 0;
}

/// Sets off for a tile of the merchant's region. False if there is no way.
bool walk_to(const TravelMap& map, Merchant& m, world::Tile goal) {
    const world::Region& region = map.world.region(m.region);
    const world::Network network = network_of(map, m);
    const auto path = world::find_path(region, network, m.tile, goal);
    if (!path) return false;
    m.path = world::waypoints(region, network, m.tile, *path);
    m.next_point = 0;
    m.steps_left = 0;
    if (m.speed == 0) m.speed = speed_on(map, m, m.tile, m.tile);
    return true;
}

/// Moves the merchant onto the signpost at the other end of its crossing.
void arrive_through(const TravelMap& map, Merchant& m) {
    const auto& signs = map.registry.episode(map.episode).signs;
    const auto mate = map.world.find_signpost(signs.at(m.crossing).mate);
    stop(m);
    m.region = mate->region;
    m.x = mate->point->x;
    m.y = mate->point->y;
    m.tile = world::tile_of(m.x, m.y);
    m.inside = Stay{m.tile.x, m.tile.y, 1, 1, mate->point->id};
    m.speed = 0;
    m.crossing.clear();
}

/// The merchant has moved onto another tile.
void enter_tile(const TravelMap& map, Merchant& m, world::Tile tile) {
    const world::Tile from = m.tile;
    m.tile = tile;
    // The steps of the leg under way keep their length; the next one takes this.
    m.speed = speed_on(map, m, from, tile);
    if (m.inside && (tile.x < m.inside->x || tile.x >= m.inside->x + m.inside->width ||
                     tile.y < m.inside->y || tile.y >= m.inside->y + m.inside->height))
        m.inside.reset();
    if (!m.inside) m.inside = place_at(map, m.region, tile, network_of(map, m));
}

}  // namespace

double distance_between(world::Tile a, world::Tile b) {
    const int dx = std::abs(a.x - b.x), dy = std::abs(a.y - b.y);
    return std::max(dx, dy) + 0.414 * std::min(dx, dy);
}

world::Network network_of(const TravelMap& map, const std::string& transporter) {
    const auto* stats = map.registry.transporter_stats(transporter, map.episode);
    return stats ? world::network_for(stats->path_type) : world::Network::Ground;
}

std::string signpost_category(const TravelMap& map, const world::SpecialPoint& sign) {
    const auto it = map.registry.buildings().find(sign.culture + "." + sign.kind);
    return it == map.registry.buildings().end() ? std::string() : it->second.category;
}

void halt(Merchant& merchant) {
    stop(merchant);
    merchant.crossing.clear();
    merchant.destination.reset();
}

bool can_travel(const TravelMap& map, world::Network network, int from_region,
                world::Tile from, int to_region, world::Tile to) {
    const auto reaches = [&](int region, world::Tile start) {
        return region == to_region &&
               (start == to || world::reaches_any(map.world.region(region), network, start, {to}));
    };
    if (reaches(from_region, from)) return true;
    std::set<std::string> seen;
    std::deque<Crossing> frontier;
    for (const Crossing& c : crossings_from(map, from_region, from, network))
        if (seen.insert(c.id).second) frontier.push_back(c);
    while (!frontier.empty()) {
        const Crossing at = frontier.front();
        frontier.pop_front();
        if (reaches(at.mate_region, at.mate_tile)) return true;
        for (const Crossing& next :
             crossings_from(map, at.mate_region, at.mate_tile, network))
            if (next.tile != at.mate_tile && seen.insert(next.id).second)
                frontier.push_back(next);
    }
    return false;
}

void send_to(Merchant& merchant, int region, world::Tile tile) {
    stop(merchant);
    merchant.crossing.clear();
    merchant.destination = Destination{region, tile};
}

void travel_tick(const TravelMap& map, Merchant& m) {
    if (walking(m)) return;
    if (!m.crossing.empty()) {
        if (m.inside && m.inside->signpost == m.crossing) {
            if (m.crossing_ticks < 0)
                m.crossing_ticks = map.registry.episode(map.episode).signs.at(m.crossing).distance;
            if (--m.crossing_ticks >= 0) return;
            arrive_through(map, m);
            // It carries straight on with where it was going.
        } else {
            const auto sign = map.world.find_signpost(m.crossing);
            const world::Tile goal = world::tile_of(sign->point->x, sign->point->y);
            if (m.tile == goal) m.inside = Stay{goal.x, goal.y, 1, 1, m.crossing};
            else if (!walk_to(map, m, goal)) {
                m.crossing.clear();
                m.destination.reset();
            }
            return;
        }
    }
    if (!m.destination) return;
    if (m.destination->region != m.region) {
        if (const std::optional<Crossing> crossing = pick_crossing(map, m)) {
            m.crossing = crossing->id;
            m.crossing_ticks = -1;
        } else {
            m.destination.reset();
        }
        return;
    }
    if (m.tile == m.destination->tile || !walk_to(map, m, m.destination->tile))
        m.destination.reset();
}

std::optional<Journey> find_journey(const TravelMap& map, Merchant m, int region,
                                    world::Tile tile) {
    // Far longer than any way there is: a guard against one that never ends.
    constexpr int kMostTicks = 100000;
    halt(m);
    m.speed = 0;
    Journey journey;
    if (m.region == region && m.tile == tile) return journey;
    if (!can_travel(map, network_of(map, m), m.region, m.tile, region, tile))
        return std::nullopt;
    send_to(m, region, tile);

    const auto arrived = [&] {
        return !walking(m) && m.crossing.empty() && m.region == region && m.tile == tile;
    };
    double walk_ms = 0;
    for (int ticks = 1; ticks <= kMostTicks; ++ticks) {
        travel_tick(map, m);
        if (!m.crossing.empty() &&
            (journey.signposts.empty() || journey.signposts.back() != m.crossing))
            journey.signposts.push_back(m.crossing);
        // The merchant's steps in a tick's time.
        for (walk_ms += kTickMs; walk_ms >= kStepMs && !arrived(); walk_ms -= kStepMs) {
            const double x = m.x, y = m.y;
            travel_step(map, m);
            journey.tiles += std::hypot(m.x - x, m.y - y);
        }
        if (arrived()) {
            journey.ticks = ticks - walk_ms / kTickMs;
            return journey;
        }
        if (!m.destination && m.crossing.empty()) break;  // it gave up
    }
    return std::nullopt;
}

void travel_step(const TravelMap& map, Merchant& m) {
    if (!walking(m)) return;
    const world::Point goal = m.path[m.next_point];
    if (m.steps_left == 0) {
        const double length = m.speed / 100.0 * kFullSpeedStep;
        if (length <= 0) return;
        const double dx = goal.x - m.x, dy = goal.y - m.y;
        const double distance = std::hypot(dx, dy);
        if (distance > 1e-6) m.direction = world::map_direction(dx, dy);
        // Whole steps, stretched to end on the point.
        m.steps_left = std::max(1, static_cast<int>(distance / length));
        m.step_x = dx / m.steps_left;
        m.step_y = dy / m.steps_left;
    }
    m.x += m.step_x;
    m.y += m.step_y;
    ++m.frame;
    if (--m.steps_left == 0) {
        m.x = goal.x;
        m.y = goal.y;
        ++m.next_point;
    }
    const world::Tile tile = world::tile_of(m.x, m.y);
    if (tile != m.tile) enter_tile(map, m, tile);
}

}  // namespace opente::sim
