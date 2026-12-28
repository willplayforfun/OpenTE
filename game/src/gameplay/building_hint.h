#pragma once

#include <string>

#include "data/registry.h"
#include "sim/economy.h"
#include "world/region.h"

namespace opente::gameplay {

/// What the bottom bar says of a building under the pointer, as up to two
/// lines. A market gives its name, population and tier, then the good it most
/// needs and the one it has most of on sale. Any other building gives its name
/// and description. `region` is the building's index in the world.
std::string building_hint(const data::DataRegistry& registry, const sim::Economy& economy,
                          int region, const world::PlacedBuilding& building);

/// What the bottom bar says of a signpost in `region`: its name, then what a
/// signpost of its kind is. "" if the episode does not name it.
std::string signpost_hint(const data::DataRegistry& registry, const world::Region& region,
                          const world::SpecialPoint& point);

}  // namespace opente::gameplay
