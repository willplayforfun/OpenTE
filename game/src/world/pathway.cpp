#include "world/pathway.h"

#include <algorithm>
#include <cstdlib>

namespace opente::world {

namespace {

enum Network { kTrail = 0, kRoad = 1, kRail = 2, kCanal = 3 };

// Incoming-direction remaps after a diagonal bridge.
constexpr int kRemapA[8] = {3, 7, 1, 5, 7, 3, 5, 1};
constexpr int kRemapB[8] = {0, 3, 7, 1, 5, 7, 3, 5};

// Canal tables, indexed by the direction of the step.
constexpr std::uint8_t kBackBits[8] = {0x83, 0x07, 0x0e, 0x1c, 0x38, 0x70, 0xe0, 0xc1};  // `dir` and the one either side
constexpr std::uint8_t kJoinSea[8]  = {0x83, 0x88, 0x0e, 0x22, 0x38, 0x88, 0xe0, 0x22};  // a canal the step may join
constexpr std::uint8_t kLeave[8]    = {0x38, 0x88, 0xe0, 0x22, 0x83, 0x88, 0x0e, 0x22};  // a canal the step may leave
// The path shape a canal may cross, met from its near (kCrossA) or far side.
constexpr std::uint8_t kCrossA[8]   = {0x28, 0x88, 0xa0, 0x22, 0x82, 0x88, 0x0a, 0x22};
constexpr std::uint8_t kCrossB[8]   = {0x82, 0x88, 0x0a, 0x22, 0x28, 0x88, 0xa0, 0x22};

constexpr int kNodeCap = 200;
constexpr int kMaxBridgeSteps = 10;

/// The connectivity bit of a direction.
std::uint8_t bit(int dir) { return static_cast<std::uint8_t>(1u << dir); }

int sign(int v) { return (v > 0) - (v < 0); }

/// Direction from one tile to another (by the signs of the offsets), -1 if equal.
int dir_to(Tile from, Tile to) {
    const int sx = sign(to.x - from.x);
    const int sy = sign(to.y - from.y);
    for (int d = 0; d < 8; ++d)
        if (kDx[d] == sx && kDy[d] == sy) return d;
    return -1;
}

std::uint8_t& network(TileConnectivity& c, int type) {
    switch (type) {
        case kTrail: return c.trail;
        case kRoad:  return c.road;
        case kRail:  return c.rail;
        default:     return c.canal;
    }
}

int network_count(const TileConnectivity& c) {
    return (c.trail != 0) + (c.road != 0) + (c.rail != 0) + (c.canal != 0);
}

/// Two bends that would sit back to back in opposite corners.
bool complementary(std::uint8_t a, std::uint8_t b) {
    return (a == 0x0a && b == 0xa0) || (a == 0x28 && b == 0x82) ||
           (a == 0x82 && b == 0x0a) || (a == 0xa0 && b == 0x28);
}

int turned(int dir, int by) { return (dir + by) & 7; }

bool has_path(const TileConnectivity& c) { return c.trail || c.road || c.rail; }

/// Whether the tile has any network or bridge.
bool occupied(const TileConnectivity& c) {
    return has_path(c) || c.canal || c.bridge != 0xff;
}

/// The coastline a canal may enter the sea through, heading `dir`.
bool sea_mouth(int dir, int land) {
    switch (dir) {
        case 0:  return land == 0x7c || land == 0x7d;
        case 1:  return land == 0xf8;
        case 2:  return land == 0xf1 || land == 0xf5;
        case 3:  return land == 0xe3;
        case 4:  return land == 0xc7 || land == 0xd7;
        case 5:  return land == 0x8f;
        case 6:  return land == 0x1f || land == 0x5f;
        default: return land == 0x3e;
    }
}

bool single_bit(std::uint8_t v) { return v != 0 && (v & (v - 1)) == 0; }

/// More than two cardinal connections.
bool junction(std::uint8_t v) {
    return ((v >> 1) & 1) + ((v >> 3) & 1) + ((v >> 5) & 1) + ((v >> 7) & 1) > 2;
}

/// `TileConnectivity::bridge_aux` for a bridge end facing `dir`.
std::uint8_t bridge_aux(int dir) {
    return (dir & 1) ? static_cast<std::uint8_t>(0x10 << (dir / 2)) : 0;
}

}  // namespace

bool too_high_for_canal(const Region& region, int x, int y) {
    return region.height_at(x, y) * 10.0f / 256.0f > 0.5f;
}

PathwayPlan::PathwayPlan(const Region& region, const std::string& path_type,
                         const data::PathPrices& prices, std::vector<bool> blocked)
    : region_(&region),
      path_type_(path_type),
      type_(path_type == "trai" ? kTrail : path_type == "road" ? kRoad
            : path_type == "rail" ? kRail : kCanal),
      prices_(prices),
      blocked_(std::move(blocked)) {}

TileConnectivity PathwayPlan::mask(const Tiles& t, int x, int y) const {
    const auto it = t.find(y * region_->width() + x);
    return it != t.end() ? it->second : region_->connectivity_at(x, y);
}

bool PathwayPlan::terrain_allowed(int x, int y) const {
    const int page = region_->terrain_page(x, y);
    return is_level_page(page) || is_desert_page(page);
}

bool PathwayPlan::blocked(int x, int y) const {
    return blocked_[static_cast<std::size_t>(y) * region_->width() + x];
}

/// Whether a waypoint may sit on this tile.
bool PathwayPlan::can_hold_waypoint(const Tiles& t, int x, int y) const {
    if (!region_->contains(x, y) || !terrain_allowed(x, y) || blocked(x, y))
        return false;
    const TileConnectivity c = mask(t, x, y);
    if (type_ == kCanal) {
        if (has_path(c)) return false;
        int links = 0;
        for (int d = 0; d < 8; ++d) links += (c.canal >> d) & 1;
        if (links > 3 || too_high_for_canal(*region_, x, y)) return false;
        if (!region_->is_water(x, y)) return true;
        const int land = land_sides(x, y);
        for (int d = 0; d < 8; ++d)
            if (sea_mouth(d, land)) return true;
        return false;
    }
    if (region_->is_water(x, y)) return false;
    if (type_ == kRail) return !c.trail && !c.road && !c.canal;
    return !c.rail && !c.canal;
}

const PathwayPlan::Tiles& PathwayPlan::tiles() const {
    return states_.empty() ? empty_ : states_.back().tiles;
}

std::vector<Tile> PathwayPlan::targets() const {
    std::vector<Tile> out;
    for (const State& state : states_) out.push_back(state.target);
    return out;
}

void PathwayPlan::truncate(std::size_t count) {
    if (states_.size() > count) states_.resize(count);
}

bool PathwayPlan::add_point(int x, int y) {
    const Tiles& current = tiles();
    if (!can_hold_waypoint(current, x, y)) return false;
    if (states_.empty()) {
        State first;
        first.point = {x, y};
        first.target = {x, y};
        states_.push_back(std::move(first));
        return true;
    }

    const State& last = states_.back();
    std::vector<Step> route;
    if (!find_route(current, {last.point.first, last.point.second}, {x, y}, route))
        return false;

    std::vector<Tile> path;
    std::vector<Bridge> bridges;
    expand(route, path, bridges);

    State next;
    next.tiles = last.tiles;
    const float segment = type_ == kCanal ? lay_canal(next.tiles, path, last.prev_tile)
                                          : lay(next.tiles, path, bridges, last.prev_tile);
    // A running total, truncated after each stretch is added.
    next.price = static_cast<int>(static_cast<float>(last.price) + segment);
    next.point = {path.back().x, path.back().y};
    next.target = {x, y};
    next.prev_tile = path[path.size() - 2].y * region_->width() + path[path.size() - 2].x;
    states_.push_back(std::move(next));
    return true;
}

// A*. Ties go to the most recently opened node; after 200 nodes it
// settles for the closed node nearest the goal.
bool PathwayPlan::find_route(const Tiles& t, Tile start, Tile goal,
                             std::vector<Step>& route) const {
    if (start == goal) return false;

    struct Node { Step step; int parent; int g; int h; bool open; };
    std::vector<Node> nodes;
    std::vector<int> open;  // newest last
    std::unordered_map<int, int> index;

    auto heuristic = [&](Tile p) {
        const int dx = std::abs(p.x - goal.x), dy = std::abs(p.y - goal.y);
        return 1000 * std::max(dx, dy) + 414 * std::min(dx, dy);
    };
    nodes.push_back({{start, -1}, -1, 0, heuristic(start), true});
    index[start.y * region_->width() + start.x] = 0;
    open.push_back(0);

    int result = -1;
    std::vector<Step> chain, found;
    while (!open.empty()) {
        std::size_t best = open.size() - 1;
        for (std::size_t i = open.size() - 1; i-- > 0;) {
            const Node& a = nodes[open[i]];
            const Node& b = nodes[open[best]];
            if (a.g + a.h < b.g + b.h) best = i;
        }
        const int current = open[best];
        open.erase(open.begin() + static_cast<std::ptrdiff_t>(best));
        nodes[current].open = false;

        const Tile pos = nodes[current].step.pos;
        if (pos == goal) { result = current; break; }

        if (static_cast<int>(nodes.size()) >= kNodeCap) {
            for (int i = 0; i < static_cast<int>(nodes.size()); ++i)
                if (!nodes[i].open && (result < 0 || nodes[i].h < nodes[result].h)) result = i;
            break;
        }

        // The current node, its parent and grandparent, newest last.
        chain.clear();
        for (int n = current, depth = 0; n >= 0 && depth < 3; n = nodes[n].parent, ++depth)
            chain.push_back(nodes[n].step);
        std::reverse(chain.begin(), chain.end());

        found.clear();
        if (type_ == kCanal) canal_neighbours(t, chain, found);
        else neighbours(t, chain, found);
        for (const Step& s : found) {
            const int g = nodes[current].g + step_cost(chain, s);
            const int key = s.pos.y * region_->width() + s.pos.x;
            const auto it = index.find(key);
            if (it == index.end()) {
                index[key] = static_cast<int>(nodes.size());
                open.push_back(static_cast<int>(nodes.size()));
                nodes.push_back({s, current, g, heuristic(s.pos), true});
                continue;
            }
            Node& node = nodes[it->second];
            if (g + node.h >= node.g + node.h) continue;
            node.step = s;
            node.parent = current;
            node.g = g;
            if (!node.open) {
                node.open = true;
                open.push_back(it->second);
            }
        }
    }

    if (result <= 0) return false;  // nothing found, or nothing nearer than the start
    for (int n = result; n >= 0; n = nodes[n].parent) {
        route.push_back(nodes[n].step);
        if (route.size() > nodes.size()) return false;
    }
    std::reverse(route.begin(), route.end());
    return true;
}

// Trail, road and rail: cardinal steps N, E, S, W.
void PathwayPlan::neighbours(const Tiles& t, const std::vector<Step>& chain,
                             std::vector<Step>& out) const {
    const std::size_t n = chain.size();
    const Tile cur = chain[n - 1].pos;
    const int back = n >= 2 ? dir_to(cur, chain[n - 2].pos) : -1;

    for (int dir = 1; dir < 8; dir += 2) {
        // Never undo the last step, or the one before it.
        if (n >= 2 && dir == opposite(dir_to(chain[n - 2].pos, cur))) continue;
        if (n >= 3 && dir == opposite(dir_to(chain[n - 3].pos, chain[n - 2].pos))) continue;

        const Tile next{cur.x + kDx[dir], cur.y + kDy[dir]};
        if (!region_->contains(next.x, next.y) || !terrain_allowed(next.x, next.y) ||
            blocked(next.x, next.y))
            continue;

        bool jumped = false;
        Tile landing{};
        if (!crossing_ok(t, cur, next, dir, back, jumped, landing)) continue;
        if (jumped) {
            out.push_back({landing, dir});
        } else if (region_->is_water(next.x, next.y)) {
            // No two jumps in a row.
            if (n >= 2 && (std::abs(cur.x - chain[n - 2].pos.x) > 1 ||
                           std::abs(cur.y - chain[n - 2].pos.y) > 1))
                continue;
            bridge_search(t, cur, dir, out);
        } else {
            out.push_back({next, dir});
        }
    }
}

// What may share a tile with what. `jumped` reports a canal crossing.
bool PathwayPlan::crossing_ok(const Tiles& t, Tile cur, Tile next, int dir, int back_dir,
                              bool& jumped, Tile& landing) const {
    const bool rail = type_ == kRail;
    const TileConnectivity here = mask(t, cur.x, cur.y);
    const TileConnectivity there = mask(t, next.x, next.y);
    // The connections this tile would gain.
    const std::uint8_t bits =
        static_cast<std::uint8_t>(bit(dir) | (back_dir >= 0 ? bit(back_dir) : 0));

    const int here_count = network_count(here);
    if (here_count == 2) {
        if (rail) {
            if (here.rail && bits != here.rail) return false;
        } else if (here.road) {
            if (!here.trail && bits != here.road) return false;
        } else if (here.trail && bits != here.trail) {
            return false;
        }
    } else if (here_count == 1) {
        if (rail) {
            if (here.road) {
                if (complementary(bits, here.road) || bits == here.road) return false;
            } else if (here.rail && complementary(bits, here.rail)) {
                return false;
            }
        } else if (here.road) {
            if (complementary(bits, here.road)) return false;
        } else if (here.trail) {
            if (complementary(bits, here.trail)) return false;
        } else if (here.rail) {
            if (complementary(bits, here.rail) || bits == here.rail) return false;
        }
    }

    const int count = network_count(there);
    if (count > 2) return false;
    if (count == 2) {
        const std::uint8_t entry = bit(opposite(dir));
        if (rail) return (there.rail & entry) != 0;
        if (there.road && there.trail) return true;
        return ((there.road | there.trail) & entry) != 0;
    }
    if (count != 1) return true;

    if (there.canal) {
        const bool clear = rail ? !there.trail && !there.road && !here.trail && !here.road
                                : !here.rail;
        if (!clear) return false;
        int dx = 0, dy = 0;
        switch (there.canal) {
            case 0x22: case 0x88: dx = 2 * kDx[dir]; dy = 2 * kDy[dir]; break;
            case 0x0e: dx = 2;  dy = -2; break;
            case 0x38: dx = 2;  dy = 2;  break;
            case 0x83: dx = -2; dy = -2; break;
            case 0xe0: dx = -2; dy = 2;  break;
            default: return false;
        }
        landing = {cur.x + dx, cur.y + dy};
        if (!region_->contains(landing.x, landing.y)) return false;
        const TileConnectivity far_side = mask(t, landing.x, landing.y);
        if (network_count(far_side) != 0 || far_side.bridge != 0xff) return false;
        jumped = true;
        return true;
    }
    if (rail) {
        if (there.road) return !single_bit(there.road) && !junction(there.road);
        return true;
    }
    if (there.rail) return !single_bit(there.rail) && !junction(there.rail);
    return true;
}

int PathwayPlan::land_sides(int x, int y) const {
    int land = 0xff;
    for (int d = 0; d < 8; ++d) {
        const int nx = x + kDx[d], ny = y + kDy[d];
        if (region_->contains(nx, ny) && region_->is_open_sea(nx, ny)) land ^= bit(d);
    }
    return land;
}

// Canals: all eight directions.
void PathwayPlan::canal_neighbours(const Tiles& t, const std::vector<Step>& chain,
                                   std::vector<Step>& out) const {
    const Tile cur = chain.back().pos;
    for (int dir = 0; dir < 8; ++dir) {
        const Tile next{cur.x + kDx[dir], cur.y + kDy[dir]};
        if (!region_->contains(next.x, next.y) ||
            too_high_for_canal(*region_, next.x, next.y) ||
            !terrain_allowed(next.x, next.y) || blocked(next.x, next.y))
            continue;
        // A canal only ends in water; it never runs along it.
        if (region_->is_water(next.x, next.y) &&
            (region_->is_water(cur.x, cur.y) || !sea_mouth(dir, land_sides(next.x, next.y))))
            continue;
        if (canal_step_ok(t, cur, next, dir, chain.size() == 1))
            out.push_back({next, dir});
    }
}

bool PathwayPlan::canal_step_ok(const Tiles& t, Tile cur, Tile next, int dir,
                                bool from_start) const {
    auto at = [&](int x, int y) {
        return region_->contains(x, y) ? mask(t, x, y) : TileConnectivity{};
    };
    const TileConnectivity here = at(cur.x, cur.y);
    const TileConnectivity there = at(next.x, next.y);
    // The two tiles either side of the step.
    const int left = turned(dir, -1), right = turned(dir, 1);
    const TileConnectivity a = at(cur.x + kDx[left], cur.y + kDy[left]);
    const TileConnectivity b = at(cur.x + kDx[right], cur.y + kDy[right]);
    const bool sides_free = !occupied(a) && !occupied(b);
    const bool diagonal = dir % 2 == 0;

    if (from_start) {
        if (region_->is_water(cur.x, cur.y) &&
            !sea_mouth(opposite(dir), land_sides(cur.x, cur.y)))
            return false;
        if (kBackBits[dir] & here.canal) return false;
    }

    // Splits a tile into its only network: false if it holds more than one.
    auto only = [](const TileConnectivity& c, int& type) {
        type = -1;
        const std::uint8_t bytes[4] = {c.trail, c.road, c.rail, c.canal};
        for (int i = 0; i < 4; ++i) {
            if (!bytes[i]) continue;
            if (type >= 0) return false;
            type = i;
        }
        return true;
    };
    auto byte_of = [](TileConnectivity c, int type) { return network(c, type); };

    if (!occupied(here)) {
        if (!occupied(there)) return !diagonal || sides_free;
        int type = -1;
        if (!only(there, type) || type < 0) return false;
        if (type == kCanal) {
            if (diagonal && !sides_free) return false;
            // Join an existing canal.
            return there.canal == kJoinSea[dir] ||
                   (!diagonal && !(there.canal & bit(opposite(dir))));
        }
        // Crossing a trail, road or railway: it must run straight across.
        const std::uint8_t v = byte_of(there, type);
        if (v == kCrossA[dir])
            return byte_of(a, type) == kCrossB[dir] && byte_of(b, type) == kCrossB[dir];
        return v == kCrossB[dir] && sides_free;
    }

    if (!occupied(there)) {
        int type = -1;
        if (!only(here, type) || type < 0) return false;
        if (type == kCanal) {
            if (!diagonal) return true;
            if (!from_start && !sides_free) return false;
            return here.canal == kLeave[dir];
        }
        // Leaving a crossing on its far side.
        const std::uint8_t v = byte_of(here, type);
        if (v == kCrossA[dir]) return sides_free;
        return v == kCrossB[dir] && byte_of(a, type) == kCrossA[dir] &&
               byte_of(b, type) == kCrossA[dir];
    }

    // Both occupied: only canal to canal.
    if (has_path(here) || has_path(there)) return false;
    if ((here.canal & bit(dir)) && (a.canal & bit(turned(dir, 2))) &&
        (there.canal & bit(opposite(dir))) && (b.canal & bit(turned(dir, -2))))
        return true;  // following an existing diagonal
    if (!diagonal)
        return !(here.canal & bit(dir)) && !(there.canal & bit(opposite(dir)));
    switch (here.canal) {
        case 0x0e: return there.canal == 0xe0;
        case 0x38: return there.canal == 0x83;
        case 0x83: return there.canal == 0x38;
        case 0xe0: return there.canal == 0x0e;
        default:   return false;
    }
}

// Three deck shapes from the same first step -- a staircase turning
// one way, a straight run, a staircase turning the other way.
void PathwayPlan::bridge_search(const Tiles& t, Tile from, int dir,
                                std::vector<Step>& out) const {
    for (const int other : {(dir + 6) & 7, dir, (dir + 2) & 7}) {
        Tile p = from;
        // A deck may run over shore, but only open water (or a deck already
        // there) calls for a bridge.
        bool needed = false;
        for (int k = 0; k < kMaxBridgeSteps; ++k) {
            const int step = (k % 2 == 0) ? dir : other;
            const int following = (k % 2 == 0) ? other : dir;
            p = {p.x + kDx[step], p.y + kDy[step]};
            if (!region_->contains(p.x, p.y) || blocked(p.x, p.y)) break;

            TileConnectivity c = mask(t, p.x, p.y);
            if (bridge_variant(c) != 0) {
                // An existing bridge is reused only along exactly its own line.
                const std::uint8_t wanted =
                    static_cast<std::uint8_t>(bit(opposite(step)) | bit(following));
                if (network(c, type_) == 0 || network(c, type_) != wanted) break;
                needed = true;
                continue;
            }
            if (region_->is_water(p.x, p.y)) continue;
            if (region_->is_open_sea(p.x, p.y)) {
                needed = true;
                continue;
            }
            if (terrain_allowed(p.x, p.y) && needed) out.push_back({p, dir});
            break;
        }
    }
}

// Straight 1000, a 90-degree turn 707 -- so diagonals come out as
// staircases.
int PathwayPlan::step_cost(const std::vector<Step>& chain, const Step& next) const {
    if (type_ == kCanal) return next.dir % 2 ? 1000 : 1414;
    const std::size_t n = chain.size();
    if (n < 2) return 1000;
    const Step& cur = chain[n - 1];
    const Step& parent = chain[n - 2];

    int incoming = cur.dir;
    const int rel = dir_to(parent.pos, cur.pos);
    if (rel % 2 == 0 &&
        std::abs(cur.pos.x - parent.pos.x) == std::abs(cur.pos.y - parent.pos.y)) {
        incoming = (rel == 0 || rel == 4) ? kRemapA[incoming] : kRemapB[incoming];
    }

    const int diff = (next.dir - incoming) & 7;
    int cost = diff == 0 ? 1000 : (diff == 2 || diff == 6) ? 707 : 0;
    if (parent.dir == next.dir) cost -= 10;

    const int dx = std::abs(next.pos.x - cur.pos.x);
    const int dy = std::abs(next.pos.y - cur.pos.y);
    if (dx <= 1 && dy <= 1) return cost;
    if (dir_to(cur.pos, next.pos) % 2 == 1)
        return 2 * (cost + 1000 * (std::max(dx, dy) - 1));
    return 2 * (cost + 707 * (dx + dy - 1));
}

// Turns jumps back into single tiles and records the bridge decks.
void PathwayPlan::expand(const std::vector<Step>& route, std::vector<Tile>& path,
                         std::vector<Bridge>& bridges) const {
    path.push_back(route.front().pos);
    bridges.push_back({});

    for (std::size_t i = 1; i < route.size(); ++i) {
        const Tile a = route[i - 1].pos;
        const Tile b = route[i].pos;
        const int dx = std::abs(b.x - a.x), dy = std::abs(b.y - a.y);
        if (dx <= 1 && dy <= 1) {
            path.push_back(b);
            bridges.push_back({});
            continue;
        }

        const int span = dir_to(a, b);
        std::vector<int> steps;
        if (span % 2 == 1) {
            steps.assign(static_cast<std::size_t>(std::max(dx, dy)), span);
        } else {
            // A staircase. An even one starts on the side chosen by the
            // direction taken after landing; an odd one on its longer axis.
            const int after = i + 1 < route.size() ? route[i + 1].dir : -1;
            int first = span == 0 ? (after == 5 ? 7 : 1)
                      : span == 2 ? (after == 7 ? 1 : 3)
                      : span == 4 ? (after == 7 ? 5 : 3)
                                  : (after == 1 ? 7 : 5);
            const int vertical = (span == 0 || span == 2) ? 1 : 5;
            const int horizontal = (span == 2 || span == 4) ? 3 : 7;
            if (dy > dx) first = vertical;
            if (dx > dy) first = horizontal;
            const int second = first == vertical ? horizontal : vertical;
            for (int k = 0; k < dx + dy; ++k) steps.push_back(k % 2 == 0 ? first : second);
        }

        const std::uint8_t depth = static_cast<std::uint8_t>(
            (region_->height_at(a.x, a.y) + region_->height_at(b.x, b.y)) / 2);
        const std::size_t deck_start = path.size();
        Tile p = a;
        for (std::size_t k = 0; k + 1 < steps.size(); ++k) {
            p = {p.x + kDx[steps[k]], p.y + kDy[steps[k]]};
            path.push_back(p);
            bridges.push_back({depth, 0});
        }
        if (path.size() > deck_start) {
            bridges[deck_start].aux = bridge_aux(opposite(steps.front()));
            const std::uint8_t end = bridge_aux(steps[steps.size() - 1]);
            if (span % 2 == 1) bridges.back().aux = static_cast<std::uint8_t>(bridges.back().aux + end);
            else bridges.back().aux = end;
        }
        path.push_back(b);
        bridges.push_back({});
    }
}

int PathwayPlan::tile_price(const TileConnectivity& c, Tile p) const {
    if (c.trail) return prices_.trai;
    if (c.road) return prices_.road;
    if (c.rail) return prices_.rail;
    if (c.canal) return prices_.cana;
    return region_->is_open_sea(p.x, p.y) ? prices_.wate : prices_.none;
}

// Prices each tile by what is already on it, then adds the new connection bits.
float PathwayPlan::lay(Tiles& t, const std::vector<Tile>& path,
                       const std::vector<Bridge>& bridges, int prev_tile) const {
    const int width = region_->width();
    float total = 0.0f;
    for (std::size_t i = 0; i < path.size(); ++i) {
        const Tile p = path[i];
        TileConnectivity c = mask(t, p.x, p.y);

        const int price = tile_price(c, p);
        int prev = -1;
        if (i > 0) prev = dir_to(p, path[i - 1]);
        else if (prev_tile >= 0) prev = dir_to(p, Tile{prev_tile % width, prev_tile / width});
        const int next = i + 1 < path.size() ? dir_to(p, path[i + 1]) : -1;

        const float factor = (prev < 0 || next < 0) ? 0.5f
                           : std::abs(prev - next) == 4 ? 1.0f : 0.707f;
        total += static_cast<float>(price) * factor;

        const bool deck = bridges[i].depth != 0xff;
        // A trail's deck, and the bank's connection onto it, are road bits.
        const bool prev_deck = i > 0 && bridges[i - 1].depth != 0xff;
        const bool next_deck = i + 1 < path.size() && bridges[i + 1].depth != 0xff;
        if (prev >= 0) {
            if (type_ == kTrail && prev_deck) c.road |= bit(prev);
            else network(c, type_) |= bit(prev);
        }
        if (next >= 0) {
            if (type_ == kTrail && next_deck) c.road |= bit(next);
            else network(c, type_) |= bit(next);
        }
        if (type_ == kTrail && deck) {
            c.road |= c.trail;
            c.trail = 0;
        }
        if (type_ == kRoad) c.trail &= static_cast<std::uint8_t>(~c.road);
        if (deck) {
            c.bridge = bridges[i].depth;
            c.bridge_aux = bridges[i].aux;
        }
        t[p.y * width + p.x] = c;
    }
    return total;
}

std::uint8_t PathwayPlan::deck_depth(Tile a, Tile b) const {
    auto alt = [&](Tile p) {
        return region_->contains(p.x, p.y) ? region_->height_at(p.x, p.y) : 0;
    };
    return static_cast<std::uint8_t>((alt(a) + alt(b)) / 2);
}

// The two side tiles of a diagonal canal step, with any bridge over the step.
// `in` points from `p` back to the previous tile.
void PathwayPlan::lay_canal_sides(Tiles& t, Tile p, int in, TileConnectivity& here) const {
    auto offset = [&](int dir, int n) { return Tile{p.x + n * kDx[dir], p.y + n * kDy[dir]}; };
    const int da = turned(in, -1), db = turned(in, 1);
    const Tile pa = offset(da, 1), pb = offset(db, 1);
    TileConnectivity a = region_->contains(pa.x, pa.y) ? mask(t, pa.x, pa.y) : TileConnectivity{};
    TileConnectivity b = region_->contains(pb.x, pb.y) ? mask(t, pb.x, pb.y) : TileConnectivity{};
    a.canal |= bit(turned(in, 1)) | bit(turned(in, 2)) | bit(turned(in, 3));
    b.canal |= bit(turned(in, -1)) | bit(turned(in, -2)) | bit(turned(in, -3));

    if (has_path(b)) {
        if (has_path(here)) {
            const std::uint8_t depth = deck_depth(offset(turned(in, -2), 1),
                                                  offset(turned(in, 2), 1));
            a.bridge = b.bridge = here.bridge = depth;
            a.bridge_aux = bridge_aux(turned(in, -3));
            b.bridge_aux = bridge_aux(turned(in, 3));
        } else {
            a.bridge = b.bridge = deck_depth(offset(da, 2), offset(db, 2));
            a.bridge_aux = bridge_aux(da);
            b.bridge_aux = bridge_aux(db);
        }
    } else if (has_path(here)) {
        here.bridge = deck_depth(offset(turned(in, -2), 1), offset(turned(in, 2), 1));
    }

    for (TileConnectivity* side : {&a, &b}) {
        if (side->trail) {
            side->road = side->trail;
            side->trail = 0;
        }
    }
    if (region_->contains(pa.x, pa.y)) t[pa.y * region_->width() + pa.x] = a;
    if (region_->contains(pb.x, pb.y)) t[pb.y * region_->width() + pb.x] = b;
}

// As `lay`, for a canal.
float PathwayPlan::lay_canal(Tiles& t, const std::vector<Tile>& path, int prev_tile) const {
    const int width = region_->width();
    float total = 0.0f;
    for (std::size_t i = 0; i < path.size(); ++i) {
        const Tile p = path[i];
        TileConnectivity c = mask(t, p.x, p.y);
        const int price = tile_price(c, p);

        int in = -1;
        if (i > 0) in = dir_to(p, path[i - 1]);
        else if (prev_tile >= 0) in = dir_to(p, Tile{prev_tile % width, prev_tile / width});
        const int out = i + 1 < path.size() ? dir_to(p, path[i + 1]) : -1;

        // The first tile of a stretch already has its incoming connection.
        if (i > 0) {
            if (in % 2 == 0) {
                lay_canal_sides(t, p, in, c);
                c.canal |= bit(turned(in, -1)) | bit(in) | bit(turned(in, 1));
            } else {
                c.canal |= bit(in);
                if (has_path(c)) {
                    c.bridge = deck_depth({p.x + kDx[turned(in, -2)], p.y + kDy[turned(in, -2)]},
                                          {p.x + kDx[turned(in, 2)], p.y + kDy[turned(in, 2)]});
                    c.bridge_aux = static_cast<std::uint8_t>(
                        bridge_aux(turned(in, 2)) + bridge_aux(turned(in, -2)));
                }
            }
        }
        if (out >= 0) {
            c.canal |= bit(out);
            if (out % 2 == 0) c.canal |= bit(turned(out, -1)) | bit(turned(out, 1));
        }

        // Line ends half price (0.707 on a diagonal); straight diagonals 1.414,
        // sharp bends 1.207.
        float factor = 1.0f;
        if (out < 0) {
            factor = (in < 0 || in % 2) ? 0.5f : 0.707f;
        } else if (in < 0) {
            factor = out % 2 ? 0.5f : 0.707f;
        } else {
            const int d = std::abs(in - out);
            if (d == 4) factor = (in % 2 && out % 2) ? 1.0f : 1.414f;
            else if (d == 3 || d == 5) factor = 1.207f;
        }
        total += static_cast<float>(price) * factor;
        t[p.y * width + p.x] = c;
    }
    return total;
}

}  // namespace opente::world
