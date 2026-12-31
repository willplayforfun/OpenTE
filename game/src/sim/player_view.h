#pragma once

// What a family can see of a game. It has nothing of the other families' routes
// or plans, but its markets are the whole records, with figures that no screen
// may show, such as the demand gathered for a good and a building's cash.
// Computer families read this and act through `sim/command.h`. No SDL.

#include <optional>
#include <set>
#include <string>
#include <vector>

#include "data/registry.h"
#include "sim/advances.h"
#include "sim/command.h"
#include "sim/family.h"
#include "sim/market_types.h"
#include "sim/merchant.h"
#include "sim/route.h"
#include "sim/travel.h"
#include "world/world.h"

namespace opente::sim {

/// A merchant of any family, as seen on the map.
struct SeenMerchant {
    int owner = 0;
    int region = 0;  // index in the world
    world::Tile tile;
};

class PlayerView {
public:
    virtual ~PlayerView() = default;

    // --- The game ---

    virtual const data::DataRegistry& registry() const = 0;
    virtual const data::Episode& episode() const = 0;
    virtual const std::string& episode_id() const = 0;
    virtual const world::World& world() const = 0;
    virtual long long tick() const = 0;
    /// The advances in use by some family.
    virtual const std::set<std::string>& technologies() const = 0;
    virtual const Advances& advances() const = 0;
    /// Every market, oldest first.
    virtual const std::vector<Market>& markets() const = 0;
    /// The market whose own building is at a tile; null if there is none.
    virtual const Market* market_hub(const MarketRef& at) const = 0;
    /// The market a building at a tile belongs to; null if none.
    virtual const Market* market_at(int region, int x, int y) const = 0;
    /// A good's price averaged over every market.
    virtual double mean_price(const std::string& commodity) const = 0;
    virtual std::vector<SeenMerchant> merchants_seen() const = 0;

    // --- The family ---

    virtual int family() const = 0;
    virtual int money() const = 0;
    virtual Home home() const = 0;
    /// Its merchants, by their place in the list of merchants.
    virtual std::vector<int> own_merchants() const = 0;
    /// One of its own merchants.
    virtual const Merchant& merchant(int index) const = 0;
    virtual const std::vector<Route>& routes() const = 0;
    virtual std::vector<int> hire_candidates() const = 0;
    virtual int hire_price() const = 0;
    /// What the capture of one of its merchants would cost.
    virtual int ransom() const = 0;
    virtual std::optional<int> graduating() const = 0;
    virtual std::optional<EncounterView> encounter() const = 0;

    // --- What the family could do ---

    virtual bool can_build(const std::string& building) const = 0;
    virtual bool can_lay(const std::string& path_type) const = 0;
    virtual std::optional<Upgrade> upgrade_for(int region, int x, int y) const = 0;
    virtual int purchase_price(const std::string& building) const = 0;
    virtual std::vector<std::string> stop_transporters(const Route& route,
                                                       std::size_t stop) const = 0;
    virtual bool markets_linked(const MarketRef& from, const MarketRef& to,
                                const std::string& transporter) const = 0;
    /// Whether one of its merchants can set out for a market from where it is.
    virtual bool can_reach(int merchant, const MarketRef& market) const = 0;
    /// The way one of its merchants would go from where it is to a market, on
    /// the transporter it has. Nothing if it cannot without changing it.
    virtual std::optional<Journey> journey_to(int merchant,
                                              const MarketRef& market) const = 0;
    /// The way from one market to another on a transporter, with the abilities
    /// of one of its merchants, or of none if -1.
    virtual std::optional<Journey> journey_between(const MarketRef& from, const MarketRef& to,
                                                   const std::string& transporter,
                                                   int merchant = -1) const = 0;
    /// A building's lines and money.
    virtual Member workings(int region, const world::PlacedBuilding& building) const = 0;
    /// The goods a building asks for and how much of each.
    virtual std::vector<DemandRow> demand_rows(
        int region, const world::PlacedBuilding& building) const = 0;
};

}  // namespace opente::sim
