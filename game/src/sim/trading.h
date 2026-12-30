#pragma once

// Merchants carrying out their orders: going to each market of a route,
// changing transporter and guards there, selling what they have too much of and
// buying what they are short of. See spec/entities.md "Merchants". No SDL.

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "data/registry.h"
#include "sim/economy.h"
#include "sim/merchant.h"
#include "sim/travel.h"

namespace opente::sim {

/// Something that happened to a merchant that its family should hear about.
struct TradeEvent {
    enum class Kind {
        Impatient,  // it has waited a long time at `market`
        Abandoned,  // it gave up `route`: `market` is out of reach
        Spent,      // it paid for a new transporter or a unit of cargo
        Sold,       // it was paid for a unit of cargo
        Captured,   // bandits took it, and it is home again; `route` it was on
        Graduated,  // it has gained `ability`, the only one left for it
    };
    Kind kind = Kind::Spent;
    int merchant = 0;  // place in the list of merchants
    std::string market;
    std::string route;
    int ability = -1;
};

/// The name of a market, as the player sees it.
std::string market_name(const world::World& world, const data::DataRegistry& registry,
                        const Economy& economy, const MarketRef& market);

/// The tile of a building a traveller on `network` stands on: for ships a sea
/// tile, or failing that water beside the sea; otherwise one it can leave from.
world::Tile standing_tile(const world::Region& region, world::Network network,
                          const world::PlacedBuilding& building);

/// Whether a market has the depot a transporter needs.
bool has_depot(const data::DataRegistry& registry, const std::string& episode,
               const Market& market, const std::string& transporter);

/// The first depot of a market that takes in travellers on `network`, or null.
const world::PlacedBuilding* depot_on(const TravelMap& map, const Market& market,
                                      world::Network network);

/// The building of a market a merchant goes to on this transporter: its depot,
/// or failing that the market itself. Null if the market is gone.
const world::PlacedBuilding* stopping_place(const TravelMap& map, const Economy& economy,
                                            const MarketRef& market,
                                            const std::string& transporter);

/// Whether a transporter can get from one market to another.
bool markets_linked(const TravelMap& map, const Economy& economy, const MarketRef& from,
                    const MarketRef& to, const std::string& transporter);

/// The units a merchant has up for sale and not yet sold, by good. `merchant` is
/// its place in the list of merchants.
std::map<std::string, int> goods_on_offer(const Economy& economy, int merchant);

/// The market a merchant is inside, if any.
const Market* market_of(const Economy& economy, const Merchant& merchant);

/// What the merchants' side of a tick works with.
struct TradeContext {
    TravelMap map;
    Economy& economy;
    const std::set<std::string>& technologies;
    std::vector<Merchant>& merchants;
    const std::vector<Route>& routes;  // the human family's
    /// Gives a family money, or takes it if `coins` is negative.
    std::function<void(int family, int coins)> money;
    std::vector<TradeEvent>& events;
    /// Whether the human family can use a transporter.
    std::function<bool(const data::Transporter&)> knows;
    /// Told each time a merchant has been paid.
    std::function<void(int merchant)> paid;
    long long now = 0;  // the game's tick
};

class MerchantTrade : public Traders {
public:
    explicit MerchantTrade(TradeContext context) : c_(std::move(context)) {}

    void sell(Market& market) override;
    void buy(Market& market) override;
    bool wants(const Market& market, int trader, const std::string& commodity) override;
    int family_of(int trader) const override;
    void traded(const std::string& commodity, int buyer, const Offer& offer,
                int price) override;

    /// Once a tick for each merchant, after the markets: finishes the orders
    /// that are done and sets it off to the next one.
    void follow_orders(Merchant& merchant);
    /// Drops every order and the route, taking back what is on offer. A merchant
    /// `staying` where it is loses nothing, even if that leaves it with more
    /// than it can carry; one setting off loses the excess.
    void clear_orders(Merchant& merchant, bool staying = true);

private:
    Merchant* trader(int number);
    /// A merchant's place in the list of merchants, and its number as a trader.
    int index_of(const Merchant& merchant) const;
    int number_of(const Merchant& merchant) const;
    int bonus(const Merchant& merchant, int ability) const;
    /// The merchant's next order, if it is for this market.
    Order* order_at(Merchant& merchant, const Market& market);
    void pay(Merchant& merchant, int coins);
    int offered(const Merchant& merchant) const;
    bool complete(const Merchant& merchant, const Order& order) const;
    /// Ends the order in hand, taking back what has not sold.
    void finish(Merchant& merchant);
    void take_back(Merchant& merchant, bool staying = false);
    void change_transporter(Merchant& merchant, const Market& market, const Stop& stop);
    /// Trades the merchant's transporter in for another and moves it to where
    /// that one waits.
    void trade_in(Merchant& merchant, const Market& market, const std::string& transporter);
    /// Sets a merchant off towards the next place on its way to `target`,
    /// changing transporter if it is at a market. False if it cannot get there.
    bool go_on(Merchant& merchant, const MarketRef& target);
    /// Sends a merchant to a place with the transporter it has, or into it if it
    /// already stands there. False if it cannot get there.
    bool head_for(Merchant& merchant, const Hop& next);
    /// Gives up the route because `target` is out of reach.
    void abandon(Merchant& merchant, const MarketRef& target);
    void change_guards(Merchant& merchant, const Market& market, const Stop& stop);

    TradeContext c_;
};

}  // namespace opente::sim
