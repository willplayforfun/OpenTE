#pragma once

// The state of one game in progress: the world, the clock and calendar, and the
// families. It has no SDL in it; scenes are views over it.

#ifdef OPENTE_AI
#error "Computer families see the game through sim/player_view.h alone"
#endif

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "data/registry.h"
#include "sim/advances.h"
#include "sim/command.h"
#include "sim/controller.h"
#include "sim/economy.h"
#include "sim/encounters.h"
#include "sim/events.h"
#include "sim/family.h"
#include "sim/market_names.h"
#include "sim/merchant.h"
#include "sim/outcome.h"
#include "sim/preferences.h"
#include "sim/random.h"
#include "sim/route.h"
#include "sim/score.h"
#include "sim/trading.h"
#include "world/world.h"

namespace opente::sim {

/// What the New Game screens choose.
struct NewGameSettings {
    std::string episode_id;
    int family = 0;  // index into the episode's players
    int colour = 1;  // 1..4: yellow, red, blue, teal (`pla1`..`pla4`)
    std::uint32_t seed = 0;  // for the starting buildings; 0 picks one at random
    GamePreferences preferences;
    /// By index into the episode's players. A family with no entry is idle; the
    /// chosen family's own entry counts only for a watched game.
    std::vector<Rival> rivals;
    /// The chosen family is played as its entry says, with nobody at the
    /// controls. For headless games.
    bool watched = false;
};

class GameSession {
public:
    static constexpr double kTickMs = sim::kTickMs;  // game-clock time
    static constexpr double kStepMs = sim::kStepMs;  // between a merchant's steps
    /// Speed codes are 8.8 fixed point, so this is 1x.
    static constexpr int kNormalSpeed = 0x100;

    /// Builds a fresh game. Null if the episode cannot be loaded. The session
    /// keeps reading `registry`, which must outlive it.
    static std::unique_ptr<GameSession> start(const data::DataRegistry& registry,
                                              const NewGameSettings& settings);

    const std::string& episode_id() const { return episode_id_; }
    const GamePreferences& preferences() const { return preferences_; }
    void set_preferences(const GamePreferences& preferences) { preferences_ = preferences; }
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
    /// The number of the family played at this machine.
    int local() const { return human().number; }
    /// The headquarters and money of the local family, or of another.
    const Home& home() const { return human().home; }
    int money() const { return human().money; }
    int money(int family) const {
        const Player* player = find_player(family);
        return player ? player->money : 0;
    }

    /// Does what a family asks, or refuses it. Every change a family makes to
    /// the game goes through here.
    Result apply(const Command& command);
    /// Gives each computer family something to play it, taking up what it
    /// remembered if the game was loaded. `factory` is kept by nobody.
    void attach_controllers(const ControllerFactory& factory);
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
    bool start_event(const std::string& type);
    /// Takes up markets and buildings placed since the last tick.
    void refresh_markets();
    /// The year a tick falls in; negative is BC.
    int year_of(long long tick) const;
    /// Whether a family's advances let it build this kind of building (the id
    /// without the culture).
    bool can_build(int family, const std::string& building) const;
    /// Whether paths of this type can be laid: once any family has the advance.
    bool can_lay(const std::string& path_type) const;
    /// What a family can raise the market at a tile to; nothing if it cannot.
    std::optional<Upgrade> upgrade_for(int family, int region, int x, int y) const;
    /// The workshop whose corner is the tile, if there is one.
    const world::PlacedBuilding* workshop_at(int region, int x, int y) const;
    /// The goods a building asks for. See `Economy::demand_rows`.
    std::vector<DemandRow> demand_rows(int region,
                                       const world::PlacedBuilding& building) const;
    /// The guards a kind of building (id without the culture) allows.
    std::vector<std::string> allowed_guards(const std::string& building) const;
    /// A building's lines and money.
    Member workings(int region, const world::PlacedBuilding& building) const;
    /// What an unowned workshop of this kind sells for.
    int purchase_price(const std::string& building) const;

    // A merchant is told by its place in `merchants()`. Nothing happens if there
    // is none there.

    const std::vector<Merchant>& merchants() const { return merchants_; }
    const Merchant* find_merchant(int merchant) const;
    Merchant* find_merchant(int merchant) {
        return const_cast<Merchant*>(std::as_const(*this).find_merchant(merchant));
    }
    /// The places in the episode's list of the merchants now on offer to a
    /// family: the first three it has not hired.
    std::vector<int> hire_candidates(int family) const;
    /// What a family's next hire costs, whoever is picked.
    int hire_price(int family) const;
    /// What the capture of one of a family's merchants costs it.
    int ransom(int family) const;
    /// Gives the merchant another transporter, free of charge. For the developer
    /// tools.
    void equip_merchant(int merchant, const std::string& transporter);

    /// A family's routes, oldest first.
    const std::vector<Route>& routes(int family) const;
    const std::vector<Route>& routes() const { return routes(local()); }
    /// Why a family cannot save a route in place of the one now called
    /// `replacing` (empty for a new one): a `rout.labl` code, or nullptr if it
    /// can.
    const char* check_route(int family, const Route& route,
                            const std::string& replacing) const;
    std::vector<TradeEvent> take_trade_events();
    /// How many merchants each family has inside a market or one of its depots.
    /// A headquarters in the market does not count.
    std::map<int, int> merchants_in(const Market& market) const;

    // --- Bandit encounters. While one of the local family's is pending the
    // clock stands still; another family's holds only the merchant concerned. ---

    /// Whether merchants can meet bandits at all: combat is on, the episode has
    /// bandits on land and it has more than one region.
    bool bandits_about() const;
    /// What there is to say of the bandits at a signpost.
    BanditOutlook bandit_outlook(int region, const std::string& signpost) const {
        return encounters_.outlook(events_, region, signpost);
    }
    /// A family's first pending encounter.
    std::optional<EncounterView> encounter(int family) const;
    std::optional<EncounterView> encounter() const { return encounter(local()); }
    /// Brings bandits upon a merchant of the player's wherever it is, whatever
    /// the chances. False if none can be raised. For the developer tools.
    bool force_encounter(int merchant);

    // What the route editor offers. A route's stops are given with their
    // markets; `stop` is a place in them.

    std::string market_name(const MarketRef& market) const;
    /// The markets a stop can name: those that can be reached from the stop
    /// before and lead on to the one after.
    std::vector<MarketRef> stop_markets(const Route& route, std::size_t stop) const;
    /// The transporters a family's stop can depart on, cheapest first.
    std::vector<std::string> stop_transporters(int family, const Route& route,
                                               std::size_t stop) const;
    /// The transporters the family knows that a stop cannot depart on because
    /// its market lacks their depot; boats only where it has water in reach.
    std::vector<std::string> depotless_transporters(int family, const Route& route,
                                                    std::size_t stop) const;
    /// Whether a stop can stand as it is: a market, a transporter it can depart
    /// on and no more cargo than that carries.
    bool stop_valid(int family, const Route& route, std::size_t stop) const;
    /// How much a transporter carries; 0 if it is not of this episode.
    int capacity_of(const std::string& transporter) const;
    const std::set<std::string>& technologies() const { return technologies_; }

    const Advances& advances() const { return advances_; }
    std::vector<AdvanceEvent> take_advance_events() { return advances_.take_events(); }
    /// See `Advances::take_due`.
    std::vector<std::string> take_due_advances() { return advances_.take_due(); }
    /// A family's first merchant with two abilities to choose between. While it
    /// is the local family's, the clock stands still until the choice is made;
    /// another family's merchant waits where it is.
    std::optional<int> graduating(int family) const;
    std::optional<int> graduating() const { return graduating(local()); }
    /// Teaches a merchant whatever it has earned. For the developer tools. False
    /// if it can learn no more.
    bool offer_ability(int merchant);
    /// While set, the clock stands still: a question is on screen.
    void hold_clock(bool held) { held_ = held; }

    // --- Scores and the end of the episode ---

    /// What a family is worth and has scored, as things stand.
    Score score_of(int family) const;
    /// True once, when the last year has just ended. The game is left paused and
    /// can be played on.
    bool take_game_over() { return std::exchange(game_over_, false); }
    /// Skips to the end of the last year. For the developer tools.
    void end_episode();

    /// PAUSE toggles; picking a speed also resumes.
    void set_speed(int code);
    void resume() { paused_ = false; }
    int speed() const { return speed_; }
    bool paused() const { return paused_; }
    /// Whether nothing is moving: paused, or a question waits for the player.
    bool halted() const { return paused_ || clock_stopped(); }

private:
    friend struct SaveCodec;  // writes and reads all of the state below

    GameSession() = default;
    void step();
    /// Lets each controller act: once a tick, or with the real time passed.
    void run_controllers(std::optional<double> real_ms);
    /// Whether the clock waits for the local player to answer something.
    bool clock_stopped() const {
        return held_ || (played() && (encounter() || graduating()));
    }
    /// Whether somebody is at the controls of the local family.
    bool played() const { return human().kind == FamilyKind::Human; }
    /// Whether a merchant waits for its family, not the local one, to answer.
    bool awaiting_answer(std::size_t merchant) const;
    const data::Episode& episode() const { return registry_->episode(episode_id_); }
    EventContext event_context();
    EncounterContext encounter_context(int family) const;
    TravelMap travel_map() const { return {world_, *registry_, episode_id_}; }
    /// Whether a family may use a transporter in this episode.
    bool knows_transporter(int family, const data::Transporter& type) const;

    // What each command does, for the family that gave it.
    Result run(int family, const command::Hire& c);
    Result run(int family, const command::MoveMerchant& c);
    Result run(int family, const command::SaveRoute& c);
    Result run(int family, const command::DeleteRoute& c);
    Result run(int family, const command::Embark& c);
    Result run(int family, const command::ClearOrders& c);
    Result run(int family, const command::ResetEarnings& c);
    Result run(int family, const command::DropCargo& c);
    Result run(int family, const command::Build& c);
    Result run(int family, const command::LayPath& c);
    Result run(int family, const command::UpgradeMarket& c);
    Result run(int family, const command::BuyWorkshop& c);
    Result run(int family, const command::SetLine& c);
    Result run(int family, const command::BuyAdvance& c);
    Result run(int family, const command::OfferAdvance& c);
    Result run(int family, const command::ChooseAbility& c);
    Result run(int family, const command::AnswerEncounter& c);
    /// A merchant of the family's; null if it has none in that place.
    Merchant* merchant_of(int family, int merchant);
    /// Whether water, or a canal if `canals`, lies in a market's radius.
    bool water_in_radius(const MarketRef& market, bool canals) const;
    MerchantTrade trade();
    /// Teaches a merchant that has been paid, if it has now earned enough.
    void teach_if_due(int merchant);
    /// Teaches a merchant. False if it can learn no more.
    bool teach_merchant(int merchant);
    /// How many merchants a family has hired.
    std::size_t hired_count(int family) const;
    /// The transporter a new merchant has: the cheapest that needs no pathway.
    std::string starting_transporter() const;
    /// Sends a captured merchant home with nothing, for a ransom.
    void capture(int merchant, int ransom);
    /// The building quotas of a region, by site group.
    std::vector<int> quotas(int region_index) const;
    /// Puts up what the advances that have just come into use allow.
    void welcome_advances();
    /// Finds the headquarters of each family on the maps.
    void find_homes();
    /// Puts each headquarters on its region's building list. Those that belong
    /// to no family in the game are left out.
    void add_headquarters(const data::DataRegistry& registry);

    std::string episode_id_;
    const data::DataRegistry* registry_ = nullptr;
    Advances advances_;
    Economy economy_;
    Events events_;
    Encounters encounters_;
    GamePreferences preferences_;
    std::set<std::string> technologies_;  // in use by some family
    bool populated_ = false;              // the starting buildings are up
    bool held_ = false;
    Random random_;
    world::World world_;
    std::vector<MarketNames> market_names_;  // one per region
    std::vector<Player> players_;
    std::vector<Merchant> merchants_;
    std::map<int, std::vector<Route>> routes_;  // by family
    std::map<int, std::unique_ptr<PlayerController>> controllers_;  // by family
    std::map<int, nlohmann::json> memories_;  // of controllers not yet attached
    std::uint32_t seed_ = 0;                  // that the controllers' own come from
    std::vector<TradeEvent> trade_events_;
    SalesRecord sales_;
    bool game_over_ = false;  // not yet taken
    std::size_t human_ = 0;

    long long tick_ = 0;
    int ticks_per_year_ = 1;
    double pending_ms_ = 0.0;
    double walk_ms_ = 0.0;
    double animation_ms_ = 0.0;
    int speed_ = kNormalSpeed;
    bool paused_ = false;
};

}  // namespace opente::sim
