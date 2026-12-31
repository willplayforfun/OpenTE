#pragma once

// One commodity in one market: its price, the money waiting to be spent on it,
// the units on offer and who is waiting to buy. See spec/simulation.md
// "Markets".

#include <deque>
#include <functional>

#include "data/types.h"

namespace opente::sim {

/// The lowest a price falls to.
inline int least_price(int base) { return base / 2; }
/// What making a unit is charged at, before the same for each of its inputs.
inline int making_cost(int base) { return base / 2; }

/// The buyer that stands for the demand of dwellings and buildings.
inline constexpr int kLocalConsumer = 0;

/// One unit on offer.
struct Offer {
    int seller = 0;  // the selling building's number in the economy
    int owner = 0;   // the seller's family, 0 if none
    int origin = 0;  // index in the world of the region the unit was made in
};

/// A unit sold by a family to someone outside it: what the special victory
/// points are counted from.
struct Sale {
    std::string commodity;
    int region = 0;  // the market's, index in the world
    int origin = 0;  // the region the unit was made in
    int family = 0;  // the seller's
    int price = 0;   // the market's, without any bonus
};

struct MarketGood {
    int base = 0;      // the commodity's base price
    float price = 0;    // starts at `base`
    int pool = 0;       // coins waiting to be spent on this good by buildings
    int workshop_want = 0;  // coins' worth of inputs workshops want this tick
    int merchant_want = 0;  // coins' worth merchants want to buy this tick
    int demand_cap_units = 0;  // units of the good the pool can build up to
    std::deque<Offer> sellers;  // oldest first
    std::deque<int> buyers;     // next first; each at most once
    std::deque<float> history;  // recent prices, oldest first
    long long since = 0;    // the tick the good came to this market
    long long demand = 0;   // coins of demand it has gathered
    int quiet_ticks = 0;    // ticks in a row that added nothing to `demand`
    int pool_before = 0;    // the pool as the tick began
};

/// A good new to a market.
MarketGood new_good(int base);

/// Puts `buyer` at the back of the queue, unless it is already in it.
void join_buyers(MarketGood& good, int buyer);

/// Puts `buyer` behind the buyers at the head of the queue that `ahead` holds
/// for, and before all the others, unless it is already in the queue.
void join_buyers_ahead(MarketGood& good, int buyer, const std::function<bool(int)>& ahead);

/// Adds what this tick brought to the good's gathered demand. `reset_after` is
/// how many ticks of nothing empty it.
void gather_demand(MarketGood& good, int reset_after);

/// What matching needs to know of the buyers other than the local consumer.
struct Buyers {
    std::function<bool(int buyer)> wants;    // whether it still wants a unit
    std::function<int(int buyer)> owner_of;  // its family, 0 if none
};

/// Sells units to the buyers in turn, one each, while there are both. A buyer
/// that still wants more goes to the back. `sale` is told of every unit, at the
/// price both sides pay and receive.
void match(MarketGood& good, const Buyers& buyers,
           const std::function<void(int buyer, const Offer& offer, int price)>& sale);

/// Moves the price after a tick's sales. `dwellings` is this market's count,
/// `largest` the most any market has, and `roll` a random number in [0, 700].
void update_price(MarketGood& good, const data::EconomyConfig& config, int dwellings,
                  int largest, int roll);

/// Records the price and caps the pool.
void close_tick(MarketGood& good, const data::EconomyConfig& config);

}  // namespace opente::sim
