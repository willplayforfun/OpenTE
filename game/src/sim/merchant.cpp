#include "sim/merchant.h"

namespace opente::sim {

std::vector<int> Merchant::held_abilities() const {
    std::vector<int> held;
    for (int ability = 0; ability < 32; ++ability)
        if (has_ability(ability)) held.push_back(ability);
    return held;
}

namespace {

bool standable(const world::Region& region, world::Tile tile) {
    if (!region.contains(tile.x, tile.y) || !world::open_ground(region, tile)) return false;
    const world::TileConnectivity& ways = region.connectivity_at(tile.x, tile.y);
    return !ways.canal || ways.road || ways.trail;
}

/// Whether a decoration or merchant is on a tile.
bool has_object(const world::Region& region, int region_index,
                const std::vector<Merchant>& merchants, world::Tile tile) {
    for (const world::Decoration& d : region.decorations())
        if (world::tile_of(d.x, d.y) == tile) return true;
    for (const Merchant& m : merchants)
        if (m.region == region_index && world::tile_of(m.x, m.y) == tile) return true;
    return false;
}

}  // namespace

std::optional<world::Tile> tile_beside(const world::Region& region, int region_index,
                                   const world::PlacedBuilding& building,
                                   const std::vector<Merchant>& merchants,
                                   Random& random) {
    const int left = building.x - 1, right = building.x + building.width;
    const int top = building.y - 1, bottom = building.y + building.height;

    // The ring round the footprint, each tile once.
    std::vector<world::Tile> ring;
    for (int x = left + 1; x <= right; ++x) ring.push_back({x, top});
    for (int y = top + 1; y <= bottom; ++y) ring.push_back({right, y});
    for (int x = right - 1; x >= left; --x) ring.push_back({x, bottom});
    for (int y = bottom - 1; y >= top; --y) ring.push_back({left, y});

    std::vector<world::Tile> clear, occupied, built;
    for (const world::Tile& tile : ring) {
        if (!standable(region, tile)) continue;
        if (region.building_at(tile.x, tile.y) || region.signpost_at(tile.x, tile.y))
            built.push_back(tile);
        else if (has_object(region, region_index, merchants, tile))
            occupied.push_back(tile);
        else
            clear.push_back(tile);
    }
    for (const std::vector<world::Tile>* tiles : {&clear, &occupied, &built}) {
        if (!tiles->empty()) return random.pick(*tiles);
    }
    return std::nullopt;
}

}  // namespace opente::sim
