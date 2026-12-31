#pragma once

// Where a computer family could build and lay paths. No SDL.

#include <optional>
#include <string>
#include <vector>

#include "sim/player_view.h"
#include "world/pathway.h"

namespace opente::ai {

/// The id of a kind of building in a region's own style; empty if it has none.
std::string building_id(const sim::PlayerView& view, int region, const std::string& tag);

/// The legal tile of a market's radius nearest `near` for a building, if the
/// family can pay for it.
std::optional<world::Tile> site_in_market(const sim::PlayerView& view, int region,
                                          const world::PlacedBuilding& market,
                                          const std::string& building, world::Tile near);

/// A path to lay between two places of a region.
struct PathPlan {
    std::vector<world::Tile> points;
    int price = 0;
};

/// A path of this type from beside one building to beside another, if one can
/// be planned the whole way.
std::optional<PathPlan> plan_path(const sim::PlayerView& view, int region,
                                  const std::string& path_type,
                                  const world::PlacedBuilding& from,
                                  const world::PlacedBuilding& to);

}  // namespace opente::ai
