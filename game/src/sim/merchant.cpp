#include "sim/merchant.h"

#include <array>
#include <cmath>

namespace opente::sim {

namespace {

// A step counts as straight if one axis is this many times the other.
constexpr double kStraightRatio = 2.414;

bool standable(const world::Region& region, int x, int y) {
    if (!region.contains(x, y)) return false;
    const int page = region.terrain_page(x, y);
    const bool ground = (page >= 4 && page <= 6) || page == 9 || page == 10;
    if (!ground) return false;
    if (region.is_water(x, y)) {
        constexpr std::array<std::array<int, 2>, 4> kSides{{{0, -1}, {1, 0}, {0, 1}, {-1, 0}}};
        for (const auto& [dx, dy] : kSides)
            if (region.contains(x + dx, y + dy) && region.terrain_page(x + dx, y + dy) == 2)
                return false;
    }
    const world::TileConnectivity& ways = region.connectivity_at(x, y);
    return !ways.canal || ways.road || ways.trail;
}

bool has_building(const world::Region& region, int x, int y) {
    for (const world::PlacedBuilding& b : region.buildings())
        if (x >= b.x && x < b.x + b.width && y >= b.y && y < b.y + b.height) return true;
    for (const world::SpecialPoint& point : region.special_points())
        if (static_cast<int>(point.x) == x && static_cast<int>(point.y) == y) return true;
    return false;
}

bool has_object(const world::Region& region, int region_index,
                const std::vector<Merchant>& merchants, int x, int y) {
    for (const world::Decoration& d : region.decorations())
        if (static_cast<int>(d.x) == x && static_cast<int>(d.y) == y) return true;
    for (const Merchant& m : merchants)
        if (m.region == region_index && static_cast<int>(m.x) == x && static_cast<int>(m.y) == y)
            return true;
    return false;
}

}  // namespace

int map_direction(double dx, double dy) {
    const double ax = std::abs(dx), ay = std::abs(dy);
    if (ax > ay * kStraightRatio) return dx > 0 ? 3 : 7;
    if (ay > ax * kStraightRatio) return dy > 0 ? 5 : 1;
    if (dx > 0) return dy > 0 ? 4 : 2;
    return dy > 0 ? 6 : 0;
}

std::optional<TilePos> tile_beside(const world::Region& region, int region_index,
                                   const world::PlacedBuilding& building,
                                   const std::vector<Merchant>& merchants,
                                   std::mt19937& random) {
    const int left = building.x - 1, right = building.x + building.width;
    const int top = building.y - 1, bottom = building.y + building.height;

    // The ring round the footprint, each tile once.
    std::vector<TilePos> ring;
    for (int x = left + 1; x <= right; ++x) ring.push_back({x, top});
    for (int y = top + 1; y <= bottom; ++y) ring.push_back({right, y});
    for (int x = right - 1; x >= left; --x) ring.push_back({x, bottom});
    for (int y = bottom - 1; y >= top; --y) ring.push_back({left, y});

    std::vector<TilePos> clear, occupied, built;
    for (const TilePos& tile : ring) {
        if (!standable(region, tile.x, tile.y)) continue;
        if (has_building(region, tile.x, tile.y))
            built.push_back(tile);
        else if (has_object(region, region_index, merchants, tile.x, tile.y))
            occupied.push_back(tile);
        else
            clear.push_back(tile);
    }
    for (const std::vector<TilePos>* tiles : {&clear, &occupied, &built}) {
        if (tiles->empty()) continue;
        std::uniform_int_distribution<std::size_t> pick(0, tiles->size() - 1);
        return (*tiles)[pick(random)];
    }
    return std::nullopt;
}

}  // namespace opente::sim
