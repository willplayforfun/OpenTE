#pragma once

// Merchants on the move: where they are told to go, the signposts that take
// them between regions, the walking itself and the places they step into.

#include <optional>
#include <string>
#include <vector>

#include "data/registry.h"
#include "sim/merchant.h"
#include "world/world.h"

namespace opente::sim {

/// The game-clock time of a tick, and between a merchant's steps.
inline constexpr double kTickMs = 500.0;
inline constexpr double kStepMs = 62.0;
/// How far one movement step goes at a speed of 100, in tiles.
inline constexpr double kFullSpeedStep = 0.375;
/// How far a merchant goes in a tick, in tiles, for each point of its speed.
inline constexpr double kTilesPerTickPerSpeed = kFullSpeedStep * (kTickMs / kStepMs) / 100.0;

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

/// How long a way is, as a merchant would go it.
struct Journey {
    double ticks = 0;  // on the way, the crossings between regions included
    double tiles = 0;  // walked
    std::vector<std::string> signposts;  // left a region by, in order
};

/// The way from where `traveller` stands to a tile of any region, found and
/// walked as a merchant with its transporter and abilities would. Nothing if it
/// cannot get there without changing transporter.
std::optional<Journey> find_journey(const TravelMap& map, Merchant traveller, int region,
                                    world::Tile tile);

}  // namespace opente::sim
