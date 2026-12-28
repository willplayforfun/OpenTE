#pragma once

// The farms, mines, workshops and demand buildings that appear by themselves.
// Each map names the places they may stand (`Region::sites`), in groups; the
// episode's region says how many of each group to put up. Nobody owns or pays
// for them. See spec/world-and-maps.md "Starting buildings".

#include <random>
#include <set>
#include <string>
#include <vector>

#include "data/registry.h"
#include "world/region.h"

namespace opente::sim {

/// Puts up a new game's buildings in `region`. Of each group's sites whose
/// building the technologies held allow, `quotas[group]` picked at random are
/// built and the rest dropped. Sites whose building is not yet allowed are left
/// in the region for `unlock_sites`.
void populate(world::Region& region, const data::DataRegistry& registry,
              const std::vector<int>& quotas, const std::set<std::string>& technologies,
              std::mt19937& random);

/// Builds on the sites waiting for any of `buildings` (ids without the culture),
/// which a new technology allows: at most `quotas[group]` of each group, picked
/// at random among those still clear. If too few are clear, others are built on
/// the nearest clear ground.
void unlock_sites(world::Region& region, const data::DataRegistry& registry,
                  const std::vector<int>& quotas, const std::vector<std::string>& buildings,
                  std::mt19937& random);

}  // namespace opente::sim
