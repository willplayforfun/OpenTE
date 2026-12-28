#pragma once

// Merchants on the move: where they are told to go, the signposts that take
// them between regions, the walking itself and the places they step into.

#include <string>

#include "data/registry.h"
#include "sim/merchant.h"
#include "world/world.h"

namespace opente::sim {

/// What a merchant travels through.
struct TravelMap {
    const world::World& world;
    const data::DataRegistry& registry;
    const std::string& episode;
};

/// Sends a merchant to a tile of any region, dropping where it was going. It
/// sets off on the next tick.
void send_to(Merchant& merchant, int region, world::Tile tile);

/// Once a tick, for a merchant that is not walking: plans the next leg, or
/// waits out a crossing between regions.
void travel_tick(const TravelMap& map, Merchant& merchant);

/// One movement step.
void travel_step(const TravelMap& map, Merchant& merchant);

}  // namespace opente::sim
