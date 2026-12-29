#pragma once

// Getting round by depots: when a merchant's transporter cannot reach where it
// is going, it travels there through markets and signposts, changing
// transporter at the markets. No SDL.

#include <deque>
#include <functional>
#include <optional>
#include <string>

#include "sim/economy.h"
#include "sim/merchant.h"
#include "sim/travel.h"

namespace opente::sim {

/// The shortest way from where a merchant is to a market, by any kind of
/// network: the places to call at in between, in order. It is empty if the two
/// are linked directly. Nothing if there is no way at all.
std::optional<std::deque<Hop>> find_depot_route(const TravelMap& map, const Economy& economy,
                                                const Merchant& merchant,
                                                const MarketRef& target);

/// The transporter to leave the market `here` with, towards `next`: the fastest
/// on the best kind of network that links the two, among those the family can
/// use and `depot_market` has the depot for. Empty if there is none.
std::string pick_transporter(const TravelMap& map, const Economy& economy,
                             const std::function<bool(const data::Transporter&)>& knows,
                             const Market& here, const Hop& next,
                             const MarketRef& depot_market);

}  // namespace opente::sim
