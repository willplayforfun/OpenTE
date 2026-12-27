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

/// Buildings change the ground they stand on: to page 9 for most, while a resource
/// building lays what its `dirt` says. Water and those two pages stay as they are.
void change_ground(world::Region& region, const data::Building& type, int x, int y) {
    const int page = region.terrain_page(x, y);
    if (page == 1 || page == 2 || page == 9 || page == 10) return;
    if (type.type != "bres" || type.dirt == "bldg") region.set_ground(x, y, 9);
    else if (type.dirt == "reso") region.set_ground(x, y, 10);
}

}  // namespace

void put_up(world::Region& region, const data::DataRegistry& registry,
            const data::Building& type, world::PlacedBuilding placed) {
    for (std::size_t i = region.buildings().size(); i-- > 0;) {
        const world::PlacedBuilding& other = region.buildings()[i];
        if (world::is_dwelling(registry.buildings(), other) && overlap(other, placed))
            region.remove_building(i);
    }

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
    put_up(region, registry, type, std::move(placed));
    if (const int shape = region.buildings().back().radius; shape != 0) {
        // A market within an emporium's radius of a city takes its plain name.
        const auto largest = registry.buildings().find(region.culture_set() + ".empo");
        region.name_market(region.buildings().size() - 1,
                           largest == registry.buildings().end()
                               ? shape
                               : largest->second.exclusion_shape_id);
    }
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
    put_up(region, registry, type, world::make_placed(building_id, type, x, y));
    return nullptr;
}

bool lay_path(GameSession& session, const data::DataRegistry& registry, int region_index,
              const world::PathwayPlan& plan, int owner) {
    Player* payer = session.find_player(owner);
    if (!payer || plan.price() > payer->money) return false;
    world::Region& region = session.world().region(region_index);
    region.set_connectivity(plan.tiles());
    for (std::size_t i = region.buildings().size(); i-- > 0;) {
        const world::PlacedBuilding& b = region.buildings()[i];
        if (world::is_dwelling(registry.buildings(), b) && in_the_way(plan, region, b))
            region.remove_building(i);
    }
    // Only a canal digs up the trees and the like in its way.
    if (plan.path_type() == "cana")
        for (const auto& [tile, connections] : plan.tiles())
            region.clear_decorations(tile % region.width(), tile / region.width());
    payer->money -= plan.price();
    return true;
}

}  // namespace opente::sim
