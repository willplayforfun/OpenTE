#include "world/placement.h"

#include <algorithm>

#include "world/radius_shapes.h"

namespace opente::world {

namespace {

int page_at(const Region& r, int x, int y) {
    return r.contains(x, y) ? r.terrain_page(x, y) : 0;
}

bool sea_beside(const Region& r, int x, int y) {
    return page_at(r, x, y - 1) == kOpenSeaPage || page_at(r, x + 1, y) == kOpenSeaPage ||
           page_at(r, x, y + 1) == kOpenSeaPage || page_at(r, x - 1, y) == kOpenSeaPage;
}

/// The depot kind that decides what a building may stand on; empty otherwise.
std::string depot_kind(const data::Building& b) {
    return b.type == "bdep" && b.category != "none" ? b.category : std::string();
}

bool signpost_on(const Region& r, int x, int y) {
    for (const SpecialPoint& sign : r.special_points())
        if (static_cast<int>(sign.x) == x && static_cast<int>(sign.y) == y) return true;
    return false;
}

/// Whether a signpost is on the footprint or touches it, corners included.
bool signpost_beside(const Region& r, const PlacedBuilding& b) {
    for (int y = b.y - 1; y <= b.y + b.height; ++y)
        for (int x = b.x - 1; x <= b.x + b.width; ++x)
            if (signpost_on(r, x, y)) return true;
    return false;
}

/// Why `b` cannot stand on this tile of its footprint, or nullptr.
const char* check_tile(const Region& r, const data::Building& b, int x, int y) {
    if (!r.contains(x, y)) return "ille";

    const int ground = page_at(r, x, y);
    const bool allowed = ground == 4 || ground == 5 || ground == 6 || ground == 9 ||
                         ground == 10 || (b.aqua && ground == kOpenSeaPage);
    if (!allowed) return b.aqua ? "shal" : "flat";

    const std::string kind = depot_kind(b);
    const bool coast = r.is_water(x, y) && (!kind.empty() || sea_beside(r, x, y));
    const TileConnectivity& c = r.connectivity_at(x, y);

    if (kind.empty()) {
        if (c.trail || c.road || c.rail || c.canal) return "onpa";
        return !b.aqua && coast ? "coas" : nullptr;
    }

    if (c.canal) return "cana";
    if (b.aqua) return c.road || c.trail || c.rail ? "brid" : nullptr;

    const bool takes_road = kind == "road";
    const bool takes_trail = kind == "road" || kind == "trai";
    const bool takes_rail = kind == "rail";
    if (!takes_road && c.road) return "road";
    if (!takes_trail && c.trail) return "trai";
    if (!takes_rail && c.rail) return "rail";
    // Road and trail depots need their path under every tile; a rail depot
    // only needs rail somewhere (checked after the loop).
    const bool empty_for_rail = takes_rail && !c.road && !c.trail;
    if (!empty_for_rail && !(takes_road && c.road) && !(takes_trail && c.trail)) return "miss";
    return coast ? "coas" : nullptr;
}

/// Canal running straight past the west, east, north and south side.
struct CanalSides { bool west, east, north, south; };

CanalSides canal_sides(const Region& r, int x, int y) {
    const auto straight = [&](int tx, int ty, int ends) {
        if (!r.contains(tx, ty)) return false;
        const int c = r.connectivity_at(tx, ty).canal;
        return (c & ends) == ends && (c & 0x55) == 0;
    };
    constexpr int kNS = 0x02 | 0x20, kEW = 0x08 | 0x80;
    return {straight(x - 1, y, kNS) && straight(x - 1, y + 1, kNS),
            straight(x + 2, y, kNS) && straight(x + 2, y + 1, kNS),
            straight(x, y - 1, kEW) && straight(x + 1, y - 1, kEW),
            straight(x, y + 2, kEW) && straight(x + 1, y + 2, kEW)};
}

bool covers(const PlacedBuilding& b, int x, int y) {
    return x >= b.x && y >= b.y && x < b.x + b.width && y < b.y + b.height;
}

/// Whether tile `(tx, ty)` lies in the market-radius shape (4/6/8/10) centred
/// on `(cx, cy)`.
bool in_radius(int shape, int cx, int cy, int tx, int ty) {
    const RowExtent* rows = radius_rows(shape);
    const int row = ty - cy + shape;
    if (!rows || row < 0 || row >= 2 * shape) return false;
    return tx >= cx + rows[row].min_dx && tx <= cx + rows[row].max_dx;
}

/// Whether two market radii share a tile.
bool radii_overlap(const PlacedBuilding& a, const PlacedBuilding& b) {
    const RowExtent* rows_a = radius_rows(a.radius);
    const RowExtent* rows_b = radius_rows(b.radius);
    if (!rows_a || !rows_b) return false;
    const int ax = a.x + a.width / 2, ay = a.y + a.height / 2;
    const int bx = b.x + b.width / 2, by = b.y + b.height / 2;
    const int top_a = ay - a.radius, top_b = by - b.radius;
    const int last = std::min(ay + a.radius, by + b.radius) - 1;
    for (int y = std::max(top_a, top_b); y <= last; ++y) {
        const RowExtent& ea = rows_a[y - top_a];
        const RowExtent& eb = rows_b[y - top_b];
        if (std::min(ax + ea.max_dx, bx + eb.max_dx) >=
            std::max(ax + ea.min_dx, bx + eb.min_dx))
            return true;
    }
    return false;
}

/// Whether every tile of the footprint is free and of the right kind.
const char* check_footprint(const Region& region, const BuildingTable& table,
                            const data::Building& type, const PlacedBuilding& placed) {
    for (int x = placed.x; x < placed.x + placed.width; ++x) {
        for (int y = placed.y; y < placed.y + placed.height; ++y) {
            if (const char* why = check_tile(region, type, x, y)) return why;
            if (signpost_on(region, x, y)) return "over";
            for (const PlacedBuilding& other : region.buildings())
                if (covers(other, x, y) && !is_dwelling(table, other)) return "over";
        }
    }
    return nullptr;
}

/// Whether a building that stands in water has the right mix of land and sea. A
/// canal port may stand along a canal instead of at the coast.
const char* check_shore(const Region& region, const data::Building& type,
                        const PlacedBuilding& placed) {
    const bool canal_port = depot_kind(type) == "cana";
    int sea_edge = 0;  // water tiles with open sea beside them
    int open_sea = 0;  // other open-sea tiles
    // The columns and rows of a canal port that hold land.
    bool land_x[2] = {false, false};
    bool land_y[2] = {false, false};
    for (int dx = 0; dx < placed.width; ++dx) {
        for (int dy = 0; dy < placed.height; ++dy) {
            const int x = placed.x + dx, y = placed.y + dy;
            if (region.is_water(x, y) && sea_beside(region, x, y)) {
                ++sea_edge;
            } else if (region.terrain_page(x, y) == kOpenSeaPage) {
                ++open_sea;
            } else if (canal_port && dx < 2 && dy < 2) {
                land_x[dx] = true;
                land_y[dy] = true;
            }
        }
    }
    if (open_sea > 1) return "watr";

    CanalSides canal{};
    if (canal_port) {
        canal = canal_sides(region, placed.x, placed.y);
        // Beside a canal, the port needs land in the half away from it.
        if ((canal.west && (canal.east || !land_x[1])) || (canal.east && !land_x[0]) ||
            (canal.north && (canal.south || !land_y[1])) || (canal.south && !land_y[0]))
            return "fuss";
    }
    const bool all_land = land_x[0] && land_x[1] && land_y[0] && land_y[1];
    if (sea_edge >= 2 && !all_land) return nullptr;
    if (!canal_port) return "land";
    return canal.west || canal.east || canal.north || canal.south ? nullptr : "rdep";
}

bool is_market(const PlacedBuilding& b) { return b.radius != 0; }

/// Markets keep their radii apart. Every other building stands in a market's
/// radius, which takes one of each kind of depot and demand building.
const char* check_markets(const Region& region, const BuildingTable& table,
                          const data::Building& type, const PlacedBuilding& placed) {
    const std::vector<PlacedBuilding>& buildings = region.buildings();
    if (type.type == "mark") {
        for (const PlacedBuilding& other : buildings)
            if (is_market(other) && radii_overlap(placed, other)) return "mkts";
        return nullptr;
    }
    const auto market = std::find_if(buildings.begin(), buildings.end(),
                                     [&](const PlacedBuilding& other) {
                                         return is_market(other) && in_market(other, placed);
                                     });
    if (market == buildings.end()) return "outs";
    if (type.type == "bdep" || type.type == "bdem") {
        for (const PlacedBuilding& other : buildings) {
            const auto it = table.find(other.id);
            if (it != table.end() && &it->second == &type && in_market(*market, other))
                return "mult";
        }
    }
    return nullptr;
}

bool rail_under(const Region& region, const PlacedBuilding& b) {
    for (int y = b.y; y < b.y + b.height; ++y)
        for (int x = b.x; x < b.x + b.width; ++x)
            if (region.connectivity_at(x, y).rail) return true;
    return false;
}

}  // namespace

bool markets_within_reach(const PlacedBuilding& a, const PlacedBuilding& b) {
    const int dx = std::abs((a.x + a.width / 2) - (b.x + b.width / 2));
    const int dy = std::abs((a.y + a.height / 2) - (b.y + b.height / 2));
    const int reach = a.radius + b.radius;
    return dx < reach && dy < reach && dx * dx + dy * dy <= reach * reach;
}

bool in_market(const PlacedBuilding& market, const PlacedBuilding& b) {
    const int cx = market.x + market.width / 2;
    const int cy = market.y + market.height / 2;
    for (int y = b.y; y < b.y + b.height; ++y)
        for (int x = b.x; x < b.x + b.width; ++x)
            if (in_radius(market.radius, cx, cy, x, y)) return true;
    return false;
}

bool is_dwelling(const BuildingTable& table, const PlacedBuilding& b) {
    const auto it = table.find(b.id);
    return it != table.end() && it->second.category == "dwel";
}

PlacedBuilding make_placed(const std::string& id, const data::Building& type, int x, int y) {
    return {id, x, y, type.footprint.width, type.footprint.height, type.exclusion_shape_id};
}

const char* check_placement(const Region& region, const BuildingTable& table,
                            const data::Building& type, int x, int y, int money) {
    if (type.build_cost > money) return "mone";

    const PlacedBuilding placed = make_placed("", type, x, y);
    if (const char* why = check_footprint(region, table, type, placed)) return why;
    if (type.aqua)
        if (const char* why = check_shore(region, type, placed)) return why;
    if (const char* why = check_markets(region, table, type, placed)) return why;
    if (depot_kind(type) == "rail" && !type.aqua && !rail_under(region, placed)) return "miss";
    // Markets and depots must keep a tile clear of signposts.
    if ((type.type == "mark" || type.type == "bdep") && signpost_beside(region, placed))
        return "cbns";
    return nullptr;
}

const char* check_spawn(const Region& region, const BuildingTable& table,
                        const data::Building& type, int x, int y) {
    const PlacedBuilding placed = make_placed("", type, x, y);
    if (const char* why = check_footprint(region, table, type, placed)) return why;
    return type.aqua ? check_shore(region, type, placed) : nullptr;
}

bool site_clear(const Region& region, const data::Building& type, int x, int y) {
    const PlacedBuilding placed = make_placed("", type, x, y);
    for (int tx = placed.x; tx < placed.x + placed.width; ++tx) {
        for (int ty = placed.y; ty < placed.y + placed.height; ++ty) {
            if (check_tile(region, type, tx, ty) || signpost_on(region, tx, ty)) return false;
            for (const PlacedBuilding& other : region.buildings())
                if (covers(other, tx, ty)) return false;
        }
    }
    return true;
}

std::vector<bool> path_blockers(const Region& region, const BuildingTable& table,
                                const std::string& path_type) {
    std::vector<bool> blocked(static_cast<std::size_t>(region.width()) * region.height());
    const auto block = [&](int x, int y) {
        if (region.contains(x, y)) blocked[static_cast<std::size_t>(y) * region.width() + x] = true;
    };

    // Depots let their own kind of path through; a road depot also takes trails.
    for (const PlacedBuilding& b : region.buildings()) {
        if (is_dwelling(table, b)) continue;
        const auto it = table.find(b.id);
        if (it != table.end()) {
            const data::Building& type = it->second;
            if (type.type == "bdep" &&
                (type.category == path_type ||
                 (type.category == "road" && path_type == "trai")))
                continue;
        }
        for (int y = b.y; y < b.y + b.height; ++y)
            for (int x = b.x; x < b.x + b.width; ++x) block(x, y);
    }
    // Signposts follow the same rule, by their kind. An Ocean Lighthouse
    // (`spde`) lets nothing through.
    for (const SpecialPoint& sign : region.special_points()) {
        const bool open = (sign.kind == "sptr" && path_type == "trai") ||
                          (sign.kind == "spro" && (path_type == "road" || path_type == "trai")) ||
                          (sign.kind == "spra" && path_type == "rail") ||
                          (sign.kind == "spca" && path_type == "cana");
        if (!open) block(static_cast<int>(sign.x), static_cast<int>(sign.y));
    }
    return blocked;
}

}  // namespace opente::world
