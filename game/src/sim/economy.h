#pragma once

// Every market in a game: which buildings belong to it, what they produce and
// buy, and how a tick changes it. See spec/simulation.md "Markets" and
// "Production".

#include <deque>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "data/registry.h"
#include "sim/market.h"
#include "sim/random.h"
#include "sim/route.h"
#include "world/world.h"

namespace opente::sim {

class Events;

/// One good a building makes.
struct Line {
    std::string commodity;
    bool on = false;
    int countdown = 0;  // ticks until the unit in hand is finished
    int duration = 0;   // ticks the unit in hand takes altogether
    std::map<std::string, int> missing;  // inputs still to be bought for it
    /// A workshop's line: it stops and starts by itself as it pays or does not.
    bool automatic = true;
};

/// How a family sets a line of a workshop it owns.
enum class LineMode {
    Active,  // works whether or not it pays
    Auto,    // works while it pays
    Off,
};

/// A building in a market.
struct Member {
    int number = 0;  // tells buildings apart in the queues; from 1
    int x = 0;       // the building's tile
    int y = 0;
    std::string id;  // key into the buildings table
    int owner = 0;   // its family, 0 if none
    int cash = 0;    // what the building has taken less what it has paid
    // Ticks until it next asks for each commodity.
    std::map<std::string, int> countdowns;
    std::vector<Line> lines;  // of a resource building or workshop
    // By input, the lines waiting for a unit of it, next first.
    std::map<std::string, std::deque<std::string>> waiting;
};

struct Market {
    MarketRef ref() const { return {region, x, y}; }

    int region = 0;  // index in the world
    int x = 0;       // the market building's tile
    int y = 0;
    std::string id;  // key into the buildings table
    std::vector<Member> members;
    std::map<std::string, MarketGood> goods;  // by commodity id
    int dwellings = 0;
    int check_in = 0;  // ticks to skip before the next population check
    int founder = 0;   // the family that built it, 0 if none
    long long founded = 0;  // the tick it was built
    /// Units a family has sold here to anyone but itself, since it was built.
    long long trades = 0;
};

/// A good a building asks for, as its window lists it.
struct DemandRow {
    std::string commodity;
    int level = 1;  // how much it asks, 1 and up
};

/// A market's population check put houses up or took one down.
struct HouseEvent {
    bool built = false;
    int region = 0;  // index in the world
    int x = 0;       // the market building's tile
    int y = 0;
    int owner = 0;   // the market's family, 0 if none
    bool sounds = true;  // whether it is heard; civil war is silent
};

/// The buyers and sellers in a market that are not buildings. Their numbers are
/// below zero.
class Traders {
public:
    virtual ~Traders() = default;
    /// Before the market's buildings work: puts goods on offer.
    virtual void sell(Market& market) = 0;
    /// After the workshops have worked: joins the queues for what is wanted.
    virtual void buy(Market& market) = 0;
    /// Whether `trader` still wants a unit of the good in this market.
    virtual bool wants(const Market& market, int trader, const std::string& commodity) = 0;
    virtual int family_of(int trader) const = 0;
    /// A unit changed hands, `buyer` and `seller` being buildings or traders.
    /// Only the traders' side of it is theirs to settle.
    virtual void traded(const std::string& commodity, int buyer, const Offer& offer,
                        int price) = 0;
};

class Economy {
public:
    Economy() = default;
    /// The markets of one episode. `registry` must outlive this.
    Economy(const data::DataRegistry& registry, const std::string& episode_id);

    /// Takes up buildings placed or removed, then runs every market for one
    /// tick. Houses come and go in `world`. `technologies` are the advances in
    /// use and `now` is the game's tick. `events` are what is going on, if
    /// anything.
    void tick(world::World& world, const std::set<std::string>& technologies,
              Random& random, long long now, Traders* traders = nullptr,
              const Events* events = nullptr);
    /// Whether the advances let the good be made and traded.
    bool available(const std::string& commodity,
                   const std::set<std::string>& technologies) const;
    /// Removes this share of the dwellings of each market in a region, and of
    /// those in no market.
    void civil_war(world::World& world, int region, float share, Random& random);
    /// Destroys the units of a good that unowned buildings have on offer in a
    /// region's markets.
    void destroy_unowned_offers(int region, const std::string& commodity);
    /// The market a building at a tile belongs to, the market itself included;
    /// null if none.
    const Market* market_at(int region, int x, int y) const;
    /// The market whose own building is at a tile; null if there is none.
    const Market* market_hub(int region, int x, int y) const;
    const Market* market_hub(const MarketRef& at) const {
        return market_hub(at.region, at.x, at.y);
    }
    /// Every market, for traders taking their goods back.
    std::vector<Market>& trading_markets() { return markets_; }
    /// What a market shows as the price of a guard; nothing if it has none to
    /// offer, for want of the guard's building or weapon.
    std::optional<int> guard_price(const Market& market, const std::string& guard,
                                   const std::set<std::string>& technologies) const;
    /// Brings the markets and their members up to date with `world`.
    void sync(const world::World& world, const std::set<std::string>& technologies,
              long long now);
    /// The market at a tile is now of the tier `id`, already on the map.
    void retier(const world::World& world, int region, int x, int y, const std::string& id);
    /// How well supplied the market's dwellings are: about 1 at base prices with
    /// nothing on offer.
    double living_standard(const Market& market) const;
    bool dwellings_want(const std::string& commodity) const;
    /// Whether the market has a good that leaves this one outdated: buildings no
    /// longer count as asking for it, though they still pay for it.
    bool outdated(const Market& market, const std::string& commodity) const;
    /// Whether some building of the market asks for the good, or needs it to
    /// make another. An outdated good counts only if it is needed for that.
    bool demanded(const Market& market, const std::string& commodity) const;
    /// Whether some building of the market makes the good.
    bool produced(const Market& market, const std::string& commodity) const;
    /// The houses put up and taken down since the last call.
    std::vector<HouseEvent> take_house_events();

    /// Oldest first.
    const std::vector<Market>& markets() const { return markets_; }
    /// How busy each market is beside the others, 1 being the average, in the
    /// order of `markets()`: three parts its trades to one part the demand its
    /// goods have gathered.
    std::vector<float> activities() const;
    /// A good's price averaged over every market, those without it counting
    /// nothing.
    double mean_price(const std::string& commodity) const;
    /// What each family has gained or paid since the last call.
    std::map<int, int> take_payments();
    /// The sales by families to others since this was last asked.
    std::vector<Sale> take_sales() { return std::exchange(sales_, {}); }
    /// Whether the building at a tile is making something.
    bool producing(int region, int x, int y) const;
    /// The market member standing at a tile; null if it is in no market.
    const Member* member_at(int region, int x, int y) const;
    /// The family played by hand, whose lines stay as they are set.
    void set_player(int family) { player_ = family; }
    /// A building's lines and money, whether or not it is in a market.
    Member workings(int region, const world::PlacedBuilding& building,
                    const std::set<std::string>& technologies) const;
    /// Sets one line of a workshop. False if it cannot be made active because
    /// the building is in no market.
    bool set_line(int region, const world::PlacedBuilding& building,
                  const std::set<std::string>& technologies, const std::string& commodity,
                  LineMode mode);
    /// The building at a tile now belongs to another family.
    void set_owner(int region, int x, int y, int owner);
    /// The goods a building asks for, whether or not it is in a market: those
    /// there from the start by id, then each as it became available. A good a
    /// newer one stands in for has no row; its demand counts towards the newer.
    std::vector<DemandRow> demand_rows(int region, const world::PlacedBuilding& building,
                                       const std::set<std::string>& technologies,
                                       const Events* events = nullptr) const;
    /// The episode's guards that a kind of building (id without the culture)
    /// allows: those whose weapon, if they need one, can be had.
    std::vector<std::string> allowed_guards(const std::string& building,
                                            const std::set<std::string>& technologies) const;

private:
    friend struct SaveCodec;

    // Which building: region, x, y and id. The id tells a building from one
    // later put up over it.
    using Key = std::tuple<int, int, int, std::string>;

    /// What one market's tick works with.
    struct Tick {
        Market& market;
        world::Region& region;  // the market's
        const std::set<std::string>& technologies;
        int largest = 0;  // the most dwellings any market has
        Random& random;
        long long now = 0;
        Traders* traders = nullptr;
        const Events* events = nullptr;
    };

    Member new_member(const world::PlacedBuilding& building);
    /// A building entering a market, with the lines and money it had before.
    Member join(const Key& key, const world::PlacedBuilding& building);
    /// Gives a building a line for each good it can now make.
    void add_lines(Member& member, const std::set<std::string>& technologies) const;
    /// Gives the market the goods the advances allow.
    void update_goods(Market& market, const std::set<std::string>& technologies,
                      long long now) const;
    void run(Tick& tick);
    /// Drops a building's lines for goods the market no longer has, and adds one
    /// for each good it can now make.
    void update_lines(Tick& tick, Member& member);
    void run_resource(Tick& tick, Member& member);
    void run_workshop(Tick& tick, Member& member);
    void order_inputs(Tick& tick, Member& member);
    void add_demand(Tick& tick, Member& member);
    /// Adds the newly available goods to the end of each building's demands.
    void update_demands(const world::World& world,
                        const std::set<std::string>& technologies);
    void trade(Tick& tick);

    void check_population(Tick& tick);
    void add_house(Tick& tick);
    void remove_house(Market& market, world::Region& region, Random& random);

    int price_of(const Market& market, const std::string& commodity) const;
    int cost(const Tick& tick, const std::string& commodity) const;
    bool profitable(Tick& tick, const std::string& commodity, float margin) const;
    int production_time(const Market& market, const std::string& commodity) const;
    /// Charges for a finished unit and puts it on offer.
    void finish_unit(Tick& tick, Member& member, const std::string& commodity);
    void pay(Member& member, int coins);

    const data::DataRegistry* registry_ = nullptr;
    const data::Episode* episode_ = nullptr;
    std::string episode_id_;
    std::vector<Market> markets_;
    std::set<Key> joined_;  // buildings that are in some market
    std::set<Key> seen_;    // buildings already taken up
    std::map<int, int> payments_;  // by family
    std::vector<Sale> sales_;      // not yet taken
    std::vector<HouseEvent> house_events_;
    std::map<Key, Member> idle_;  // buildings with lines that are in no market
    std::map<Key, std::vector<std::string>> demands_;  // goods asked for, in order
    int player_ = 0;
    int last_number_ = 0;
};

}  // namespace opente::sim
