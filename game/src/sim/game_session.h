#pragma once

// The state of one game in progress: the world, the clock and calendar, and the
// families. It has no SDL in it; scenes are views over it.

#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "data/registry.h"
#include "sim/advances.h"
#include "sim/combat.h"
#include "sim/economy.h"
#include "sim/events.h"
#include "sim/market_names.h"
#include "sim/merchant.h"
#include "sim/outcome.h"
#include "sim/random.h"
#include "sim/route.h"
#include "sim/trading.h"
#include "world/world.h"

namespace opente::sim {

/// What the New Game screens choose.
struct NewGameSettings {
    std::string episode_id;
    int family = 0;  // index into the episode's players
    int colour = 1;  // 1..4: yellow, red, blue, teal (`pla1`..`pla4`)
    std::uint32_t seed = 0;  // for the starting buildings; 0 picks one at random
    bool random_events = true;      // whether events start by chance
    bool historical_events = true;  // whether the episode's set events happen
};

struct Player {
    std::string family;
    std::string region;  // start region id
    int colour = 1;
    int money = 0;
    int number = 0;  // 1-based `play` record; what a building's owner refers to
};

/// The next tier a market can be raised to.
struct Upgrade {
    std::string tier;      // "mark", "baza" or "empo"
    std::string building;  // key into the buildings table
    int price = 0;         // the difference in building costs
};

/// What came of trying to hire a merchant.
enum class Hiring {
    Hired,
    NotOnOffer,  // no candidate picked, or not one of those on offer
    TooDear,
    NoRoom,      // nowhere to stand beside the headquarters
};

/// Bandits a merchant has run into, until the player has said what to do.
struct PendingEncounter {
    int merchant = 0;                  // place in the list of merchants
    std::string signpost;              // the one it was leaving by
    std::vector<std::string> bandits;  // the type of each, ids into the bandits table
};

/// What the player is shown of the pending encounter.
struct EncounterView {
    int merchant = 0;
    std::string signpost;
    std::string from_region;  // index-free names, for the sentence about where
    std::string to_region;
    std::string signpost_name;
    combat::Group group;
    std::vector<std::string> bandits;
    int bribe = 0;
    int fight_odds = 0;
    int parley_odds = 0;
    int flee_odds = 0;
    int abandon_odds = 0;
    bool can_parley = false;   // the family can pay the bribe
    bool can_abandon = false;  // there is cargo, and it is not at sea
};

enum class CombatChoice { Fight, Parley, Flee, Abandon };

enum class CombatOutcome {
    Won,
    Lost,
    Bribed,
    RefusedWon,   // the bribe was refused and the guards won
    RefusedLost,  // the bribe was refused and the guards lost
    GotAway,
    Caught,
};

struct CombatReport {
    CombatOutcome outcome = CombatOutcome::GotAway;
    std::string merchant;  // name
    std::string bandits;   // the type the party is called after
    int coins = 0;         // won from the bandits
    int bribe = 0;
    int ransom = 0;
};

/// The human family's headquarters.
struct Home {
    int region = 0;  // index in the world
    int x = 0;       // tile
    int y = 0;
};

class GameSession {
public:
    static constexpr double kTickMs = 500.0;  // game-clock time
    static constexpr double kStepMs = 62.0;   // between a merchant's steps
    /// Speed codes are 8.8 fixed point, so this is 1x.
    static constexpr int kNormalSpeed = 0x100;

    /// Builds a fresh game. Null if the episode cannot be loaded. The session
    /// keeps reading `registry`, which must outlive it.
    static std::unique_ptr<GameSession> start(const data::DataRegistry& registry,
                                              const NewGameSettings& settings);

    const std::string& episode_id() const { return episode_id_; }
    world::World& world() { return world_; }
    const world::World& world() const { return world_; }
    /// What names the markets built in a region.
    MarketNames& market_names(int region) {
        return market_names_[static_cast<std::size_t>(region)];
    }

    const std::vector<Player>& players() const { return players_; }
    const Player& human() const { return players_[human_]; }
    /// The family with this `number`; null if it is not in the game.
    const Player* find_player(int number) const;
    Player* find_player(int number) {
        return const_cast<Player*>(std::as_const(*this).find_player(number));
    }
    const Home& home() const { return home_; }
    int money() const { return players_[human_].money; }
    /// The flag colour of a building's owner: 1..4, or 0 (white) if unowned.
    int colour_of(int owner) const;
    /// The animation clock: real time that stops while paused and ignores the
    /// speed setting.
    double animation_ms() const { return animation_ms_; }
    /// Runs the clock for `real_ms` of real time.
    void advance(double real_ms);
    long long tick() const { return tick_; }
    int year() const { return year_of(tick_); }  // negative is BC

    const Economy& economy() const { return economy_; }
    std::vector<HouseEvent> take_house_events() { return economy_.take_house_events(); }
    /// War, famine and the rest.
    const Events& events() const { return events_; }
    std::vector<EventNotice> take_event_notices() { return events_.take_notices(); }
    /// Starts an event wherever one of this type can happen. For the developer
    /// tools. False if it can happen nowhere.
    bool force_event(const std::string& type);
    /// Takes up markets and buildings placed since the last tick.
    void refresh_markets();
    /// The year a tick falls in; negative is BC.
    int year_of(long long tick) const;
    /// Whether the human family's advances let it build this kind of building.
    bool can_build(const std::string& building) const;
    /// What the market at a tile can become; nothing if it cannot grow.
    std::optional<Upgrade> upgrade_for(int region, int x, int y) const;
    /// Raises the market at a tile to the next tier, paid by the human family.
    Outcome upgrade_market(int region, int x, int y);
    /// The workshop whose corner is the tile, if there is one.
    const world::PlacedBuilding* workshop_at(int region, int x, int y) const;
    /// The goods a building asks for. See `Economy::demand_rows`.
    std::vector<DemandRow> demand_rows(int region,
                                       const world::PlacedBuilding& building) const;
    /// The guards a kind of building (id without the culture) allows.
    std::vector<std::string> allowed_guards(const std::string& building) const;
    /// A building's lines and money.
    Member workings(int region, const world::PlacedBuilding& building) const;
    /// Sets a line of one of the human family's workshops.
    Outcome set_line(int region, int x, int y, const std::string& commodity, LineMode mode);
    /// What an unowned workshop of this kind sells for.
    int purchase_price(const std::string& building) const;
    /// Buys the unowned workshop at a tile for the human family.
    Outcome buy_workshop(int region, int x, int y);

    // A merchant is told by its place in `merchants()`. Nothing happens if there
    // is none there.

    const std::vector<Merchant>& merchants() const { return merchants_; }
    const Merchant* find_merchant(int merchant) const;
    Merchant* find_merchant(int merchant) {
        return const_cast<Merchant*>(std::as_const(*this).find_merchant(merchant));
    }
    /// The places in the episode's list of the merchants now on offer: the
    /// first three the human family has not hired.
    std::vector<int> hire_candidates() const;
    /// What the next hire costs, whoever is picked.
    int hire_price() const;
    void send_merchant(int merchant, int region, int x, int y);
    /// Gives the merchant another transporter, free of charge.
    void equip_merchant(int merchant, const std::string& transporter);
    /// Hires a candidate (-1 for none picked), who walks out of the headquarters.
    Hiring hire_merchant(int candidate);

    /// The human family's routes, oldest first.
    const std::vector<Route>& routes() const { return routes_; }
    /// Why a route cannot be saved in place of the one now called `replacing`
    /// (empty for a new one): a `rout.labl` code, or nullptr if it can.
    const char* check_route(const Route& route, const std::string& replacing) const;
    /// Saves a route, over the one of its own name or else as a new one: saving
    /// `replacing` under another name keeps both. Returns nullptr, or why not.
    const char* save_route(Route route, const std::string& replacing);
    /// Merchants on the route finish their lap and then stop.
    void delete_route(const std::string& name);
    /// Sends a merchant round a route, dropping what it was doing. False if the
    /// route carries a good that no longer exists.
    bool embark(int merchant, const std::string& route);
    /// Stops a merchant and drops its orders and route.
    void clear_orders(int merchant);
    void reset_earnings(int merchant);
    /// Throws away one unit a merchant carries, or `on_offer`, one it has up
    /// for sale.
    void drop_cargo(int merchant, const std::string& good, bool on_offer);
    std::vector<TradeEvent> take_trade_events();

    // --- Bandit encounters. While one is pending the clock stands still. ---

    /// Whether merchants can meet bandits at all: combat is on, the episode has
    /// bandits on land and it has more than one region.
    bool bandits_about() const;
    void set_combat_enabled(bool enabled) { combat_enabled_ = enabled; }
    /// The first pending encounter.
    std::optional<EncounterView> encounter() const;
    /// Answers it. Nothing if there is none, or the choice is not open.
    std::optional<CombatReport> resolve_encounter(CombatChoice choice);
    /// Brings bandits upon a merchant of the player's wherever it is, whatever
    /// the chances. False if none can be raised. For the developer tools.
    bool force_encounter(int merchant);

    // What the route editor offers. A route's stops are given with their
    // markets; `stop` is a place in them.

    std::string market_name(const MarketRef& market) const;
    /// The markets a stop can name: those that can be reached from the stop
    /// before and lead on to the one after.
    std::vector<MarketRef> stop_markets(const Route& route, std::size_t stop) const;
    /// The transporters a stop can depart on, cheapest first.
    std::vector<std::string> stop_transporters(const Route& route, std::size_t stop) const;
    /// The transporters the family knows that a stop cannot depart on because
    /// its market lacks their depot; boats only where it has water in reach.
    std::vector<std::string> depotless_transporters(const Route& route,
                                                    std::size_t stop) const;
    /// Whether a stop can stand as it is: a market, a transporter it can depart
    /// on and no more cargo than that carries.
    bool stop_valid(const Route& route, std::size_t stop) const;
    /// How much a transporter carries; 0 if it is not of this episode.
    int capacity_of(const std::string& transporter) const;
    const std::set<std::string>& technologies() const { return technologies_; }

    const Advances& advances() const { return advances_; }
    /// Buys or licenses an advance for the human family. False if it is not on
    /// sale to them or they cannot pay.
    bool buy_advance(const std::string& id);
    /// Offers an advance the human family has alone to the others.
    void offer_advance(const std::string& id);
    std::vector<AdvanceEvent> take_advance_events() { return advances_.take_events(); }
    /// The human family's first merchant with two abilities to choose between.
    /// The clock stands still until the choice is made.
    std::optional<int> graduating() const;
    /// Gives a merchant one of the two abilities it was offered.
    void choose_ability(int merchant, int ability);
    /// Offers a merchant an ability whatever it has earned. For the developer
    /// tools. False if it can learn no more.
    bool offer_ability(int merchant);
    /// While set, the clock stands still: a question is on screen.
    void hold_clock(bool held) { held_ = held; }
    /// The same, for the encounter window while it shows how things went.
    void hold_for_encounter(bool held) { encounter_shown_ = held; }

    /// PAUSE toggles; picking a speed also resumes.
    void set_speed(int code);
    int speed() const { return speed_; }
    bool paused() const { return paused_; }

private:
    friend struct SaveCodec;  // writes and reads all of the state below

    GameSession() = default;
    void step();
    EventContext event_context() {
        return {world_, economy_, technologies_, random_, ticks_per_year_, combat_enabled_};
    }
    TravelMap travel_map() const { return {world_, *registry_, episode_id_}; }
    /// Whether the human family may use a transporter in this episode.
    bool knows_transporter(const data::Transporter& type) const;
    /// Whether water, or a canal if `canals`, lies in a market's radius.
    bool water_in_radius(const MarketRef& market, bool canals) const;
    MerchantTrade trade();
    /// Looks whether a merchant that has been paid is due another ability.
    void reward(int merchant, bool whatever_earned = false);
    /// The transporter a new merchant has: the cheapest that needs no pathway.
    std::string starting_transporter() const;
    /// Every signpost's force as the game starts.
    void raise_bandits();
    /// Every so often, each signpost's force moves a step back towards what it
    /// is when left alone.
    void recover_bandits();
    /// Rolls for an encounter for a merchant setting out from a signpost.
    void meet_bandits(int merchant);
    bool raise_encounter(int merchant, const std::string& signpost);
    int ransom_for(const Merchant& merchant) const;
    std::vector<combat::Fighter> guard_party(const Merchant& merchant) const;
    std::vector<combat::Fighter> bandit_party(const std::vector<std::string>& types) const;
    std::vector<combat::Cargo> cargo_of(const Merchant& merchant) const;
    int ability_bonus(const Merchant& merchant, int ability) const;
    int flee_speed(const Merchant& merchant) const;
    /// Whether a signpost takes boats.
    bool at_sea(const std::string& signpost) const;
    /// Fights it out; true if the guards won. A loss ends in capture.
    bool fight_encounter(int& coins);
    void strengthen_bandits(const std::string& signpost,
                            const std::vector<combat::Cargo>& cargo, int coins);
    void capture(int merchant);
    /// The building quotas of a region, by site group.
    std::vector<int> quotas(int region_index) const;
    /// Puts up what the advances that have just come into use allow.
    void welcome_advances();
    /// Finds the headquarters of `play` record `family` (0-based).
    void find_home(int family);
    /// Puts each headquarters on its region's building list. Those that belong
    /// to no family in the game are left out.
    void add_headquarters(const data::DataRegistry& registry);

    std::string episode_id_;
    const data::DataRegistry* registry_ = nullptr;
    Advances advances_;
    Economy economy_;
    Events events_;
    std::set<std::string> technologies_;  // in use by some family
    bool populated_ = false;              // the starting buildings are up
    bool held_ = false;
    Random random_;
    world::World world_;
    std::vector<MarketNames> market_names_;  // one per region
    std::vector<Player> players_;
    std::vector<Merchant> merchants_;
    std::vector<Route> routes_;
    std::vector<TradeEvent> trade_events_;
    std::map<std::string, int> bandit_force_;  // by signpost id
    std::deque<PendingEncounter> encounters_;  // first to be answered first
    bool combat_enabled_ = true;               // a preference; not saved
    bool encounter_shown_ = false;
    std::size_t human_ = 0;
    Home home_;

    long long tick_ = 0;
    int ticks_per_year_ = 1;
    double pending_ms_ = 0.0;
    double walk_ms_ = 0.0;
    double animation_ms_ = 0.0;
    int speed_ = kNormalSpeed;
    bool paused_ = false;
};

}  // namespace opente::sim
