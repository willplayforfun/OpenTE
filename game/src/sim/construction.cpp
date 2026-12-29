#include "sim/construction.h"

#include <utility>

#include "world/placement.h"

namespace opente::sim {

namespace {

bool overlap(const world::PlacedBuilding& a, const world::PlacedBuilding& b) {
    return a.x < b.x + b.width && b.x < a.x + a.width &&
           a.y < b.y + b.height && b.y < a.y + a.height;
}

bool in_the_way(const world::PathwayPlan& plan, const world::Region& region,
                const world::PlacedBuilding& b) {
    for (int y = b.y; y < b.y + b.height; ++y)
        for (int x = b.x; x < b.x + b.width; ++x)
            if (plan.tiles().contains(y * region.width() + x)) return true;
    return false;
}

/// Most buildings lay their own ground, while a resource building lays what its
/// `dirt` says. Sea, and ground laid before, stay as they are.
void change_ground(world::Region& region, const data::Building& type, int x, int y) {
    const int page = region.terrain_page(x, y);
    if (world::is_sea_page(page) || page == world::kBuiltGroundPage ||
        page == world::kResourceGroundPage)
        return;
    if (type.type != "bres" || type.dirt == "bldg")
        region.set_ground(x, y, world::kBuiltGroundPage);
    else if (type.dirt == "reso")
        region.set_ground(x, y, world::kResourceGroundPage);
}

/// How far a market may be from a city to take its plain name: the radius of an
/// emporium, whatever its own tier.
int city_reach(const data::DataRegistry& registry, const world::Region& region,
               const world::PlacedBuilding& market) {
    const auto emporium = registry.buildings().find(region.culture_set() + ".empo");
    return emporium == registry.buildings().end() ? market.radius
                                                  : emporium->second.exclusion_shape_id;
}

}  // namespace

void put_up(world::Region& region, const data::DataRegistry& registry,
            const data::Building& type, world::PlacedBuilding placed) {
    region.remove_buildings([&](const world::PlacedBuilding& other) {
        return world::is_dwelling(registry.buildings(), other) && overlap(other, placed);
    });
    for (int ty = placed.y; ty < placed.y + placed.height; ++ty) {
        for (int tx = placed.x; tx < placed.x + placed.width; ++tx) {
            change_ground(region, type, tx, ty);
            region.clear_decorations(tx, ty);
        }
    }
    region.add_building(std::move(placed));
}

bool build(GameSession& session, const data::DataRegistry& registry, int region_index,
           const std::string& building_id, int x, int y, int owner) {
    Player* payer = session.find_player(owner);
    const auto it = registry.buildings().find(building_id);
    if (!payer || it == registry.buildings().end()) return false;
    const data::Building& type = it->second;
    world::Region& region = session.world().region(region_index);
    if (world::check_placement(region, registry.buildings(), type, x, y, payer->money))
        return false;
    world::PlacedBuilding placed = world::make_placed(building_id, type, x, y);
    placed.owner = owner;
    placed.rotation = world::facing(region, type, x, y);
    if (placed.radius != 0)
        placed.name = session.market_names(region_index)
                          .next(region, placed, city_reach(registry, region, placed));
    put_up(region, registry, type, std::move(placed));
    payer->money -= type.build_cost;
    return true;
}

const char* spawn_resource(GameSession& session, const data::DataRegistry& registry,
                           int region_index, const std::string& building_id, int x, int y) {
    const auto it = registry.buildings().find(building_id);
    if (it == registry.buildings().end() || it->second.type != "bres") return "ille";
    const data::Building& type = it->second;
    world::Region& region = session.world().region(region_index);
    if (const char* why = world::check_spawn(region, registry.buildings(), type, x, y)) return why;
    world::PlacedBuilding placed = world::make_placed(building_id, type, x, y);
    placed.rotation = world::facing(region, type, x, y);
    put_up(region, registry, type, std::move(placed));
    return nullptr;
}

bool lay_path(GameSession& session, const data::DataRegistry& registry, int region_index,
              const world::PathwayPlan& plan, int owner) {
    Player* payer = session.find_player(owner);
    if (!payer || plan.price() > payer->money) return false;
    world::Region& region = session.world().region(region_index);
    region.set_connectivity(plan.tiles());
    region.remove_buildings([&](const world::PlacedBuilding& b) {
        return world::is_dwelling(registry.buildings(), b) && in_the_way(plan, region, b);
    });
    // Only a canal digs up the trees and the like in its way.
    if (plan.path_type() == "cana")
        for (const auto& [tile, connections] : plan.tiles())
            region.clear_decorations(tile % region.width(), tile / region.width());
    payer->money -= plan.price();
    return true;
}

}  // namespace opente::sim
