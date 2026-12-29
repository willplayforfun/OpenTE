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

/// What a transporter travels on in this episode.
world::Network network_of(const TravelMap& map, const std::string& transporter);

/// A signpost's building category, which says who can use it.
std::string signpost_category(const TravelMap& map, const world::SpecialPoint& sign);

/// Roughly how far apart two tiles are, going straight and diagonally.
double distance_between(world::Tile a, world::Tile b);

/// Sends a merchant to a tile of any region, dropping where it was going. It
/// sets off on the next tick.
void send_to(Merchant& merchant, int region, world::Tile tile);

/// Stops a merchant where it is and forgets where it was going.
void halt(Merchant& merchant);

/// Whether a traveller on `network` can get from one tile to another, by
/// signpost if they are in different regions.
bool can_travel(const TravelMap& map, world::Network network, int from_region,
                world::Tile from, int to_region, world::Tile to);

/// Once a tick, for a merchant that is not walking: plans the next leg, or
/// waits out a crossing between regions.
void travel_tick(const TravelMap& map, Merchant& merchant);

/// One movement step.
void travel_step(const TravelMap& map, Merchant& merchant);

}  // namespace opente::sim
