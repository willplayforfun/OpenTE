#pragma once

// Putting up buildings and laying paths: what changes in the world and who pays.
// Where they may go is decided by world/placement.h and world/pathway.h.

#include <string>

#include "data/registry.h"
#include "sim/game_session.h"
#include "world/pathway.h"

namespace opente::sim {

/// Builds `building_id` with its top tile at `(x, y)` of a region, for the family
/// numbered `owner`, who pays for it. Dwellings and decoration in its way are
/// destroyed. Returns false, changing nothing, if it may not stand there or the
/// family cannot afford it.
bool build(GameSession& session, const data::DataRegistry& registry, int region_index,
           const std::string& building_id, int x, int y, int owner);

/// Developer tool: puts down a resource building, unowned and free, destroying
/// the dwellings under it. Returns nullptr, or the `uist.mess.<code>` key of why
/// it may not stand there.
const char* spawn_resource(GameSession& session, const data::DataRegistry& registry,
                           int region_index, const std::string& building_id, int x, int y);

/// Puts `placed`, a building of `type`, on the map: the dwellings under it go,
/// as does the decoration, and the ground changes. Nothing is checked or paid.
void put_up(world::Region& region, const data::DataRegistry& registry,
            const data::Building& type, world::PlacedBuilding placed);

/// Lays a planned path in the region it was planned for, paid by the family
/// numbered `owner`. Dwellings in its way are destroyed. Returns false, changing
/// nothing, if they cannot afford it.
bool lay_path(GameSession& session, const data::DataRegistry& registry, int region_index,
              const world::PathwayPlan& plan, int owner);

}  // namespace opente::sim
