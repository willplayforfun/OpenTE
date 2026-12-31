#pragma once

// Sums a computer family can do from its view, with no judgement in them. No
// SDL.

#include <optional>
#include <string>

#include "ai/survey.h"
#include "sim/player_view.h"

namespace opente::ai {

/// A good's price in a market; its base price where it has none.
int price_of(const sim::PlayerView& view, const sim::Market& market, const std::string& good);

/// The units a tick a market takes of a good at a price: what its buildings save
/// up to buy, more slowly the dearer it is, and what its workshops use.
double units_taken(const sim::PlayerView& view, const Flow& flow, const std::string& good,
                   double price);

/// What a unit made in a market fetches over what it costs to make, inputs
/// bought there. Nothing if an input is not to be had.
std::optional<double> unit_margin(const sim::PlayerView& view, const sim::Market& market,
                                  const std::string& good);

/// What a round of a route gains at today's prices: each stop's load sold at the
/// next stop.
double route_margin(const sim::PlayerView& view, const sim::Route& route);

/// The way round a route: each leg on the transporter its stop departs on, and
/// back to the first, as one of the family's merchants would go it (or any, if
/// -1). Waiting at the markets is not counted. Nothing if a leg cannot be gone.
std::optional<sim::Journey> route_journey(const sim::PlayerView& view, const sim::Route& route,
                                          int merchant = -1);

/// What an answer to bandits is expected to cost. The load is counted at base
/// prices.
double expected_cost(const sim::PlayerView& view, const sim::EncounterView& met,
                     sim::CombatChoice choice);

}  // namespace opente::ai
