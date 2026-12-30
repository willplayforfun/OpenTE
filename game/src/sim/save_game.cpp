#include "sim/save_game.h"

#include <algorithm>
#include <utility>

#include "world/world.h"

// How each type is written: under the names of its members, all of which must be
// there on reading. A change to a list below changes the save format; see
// `kSaveFormatVersion`. The functions are found by argument-dependent lookup, so
// each sits in the namespace of its type.

namespace opente::world {

// The small ones, of which there are many, are lists without names.

static void to_json(nlohmann::json& j, const Tile& t) { j = {t.x, t.y}; }
static void from_json(const nlohmann::json& j, Tile& t) {
    j.at(0).get_to(t.x);
    j.at(1).get_to(t.y);
}

static void to_json(nlohmann::json& j, const Point& p) { j = {p.x, p.y}; }
static void from_json(const nlohmann::json& j, Point& p) {
    j.at(0).get_to(p.x);
    j.at(1).get_to(p.y);
}

static void to_json(nlohmann::json& j, const TileConnectivity& c) {
    j = {c.trail, c.road, c.rail, c.canal, c.bridge, c.bridge_aux};
}
static void from_json(const nlohmann::json& j, TileConnectivity& c) {
    j.at(0).get_to(c.trail);
    j.at(1).get_to(c.road);
    j.at(2).get_to(c.rail);
    j.at(3).get_to(c.canal);
    j.at(4).get_to(c.bridge);
    j.at(5).get_to(c.bridge_aux);
}

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(PlacedBuilding, id, x, y, width, height, radius, owner,
                                   rotation, name)
// `from_json` for a site is the map loader's.
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_ONLY_SERIALIZE(BuildingSite, group, culture, spec, rotation,
                                                  x, y)

}  // namespace opente::world

namespace opente::sim {

static void to_json(nlohmann::json& j, const MarketRef& m) { j = {m.region, m.x, m.y}; }
static void from_json(const nlohmann::json& j, MarketRef& m) {
    j.at(0).get_to(m.region);
    j.at(1).get_to(m.x);
    j.at(2).get_to(m.y);
}

static void to_json(nlohmann::json& j, const Offer& o) { j = {o.seller, o.owner, o.origin}; }
static void from_json(const nlohmann::json& j, Offer& o) {
    j.at(0).get_to(o.seller);
    j.at(1).get_to(o.owner);
    j.at(2).get_to(o.origin);
}

/// Each good's units as the regions they were made in.
static void to_json(nlohmann::json& j, const Cargo& c) { j = c.units(); }
static void from_json(const nlohmann::json& j, Cargo& c) {
    c.clear();
    for (const auto& [good, origins] : j.get<Cargo::Units>())
        for (const int origin : origins) c.add(good, origin);
}

// A headquarters is where the maps put it, so it is not kept.
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Player, family, region, colour, money, number, kind,
                                   difficulty)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(GamePreferences, combat, random_events, historical_events)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Stop, market, transporter, cargo, guards)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Route, name, stops)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Order, stop, active, waited)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Destination, region, tile)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Stay, x, y, width, height, signpost)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Hop, market, signpost)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Merchant, name, owner, roster_index, transporter, abilities,
                                   route, orders, via, cargo, guards, earnings,
                                   lifetime_earnings, offer, region, x, y, direction, frame,
                                   tile, inside, destination, crossing, crossing_ticks, path,
                                   next_point, speed, step_x, step_y, steps_left)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(TradeEvent, kind, merchant, market, route, ability)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(PendingEncounter, merchant, signpost, bandits)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Line, commodity, on, countdown, duration, missing, automatic)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Member, number, x, y, id, owner, cash, countdowns, lines,
                                   waiting)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(MarketGood, base, price, pool, workshop_want, merchant_want,
                                   demand_cap_units, sellers, buyers, history, since, demand,
                                   quiet_ticks, pool_before)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Market, region, x, y, id, members, goods, dwellings, check_in,
                                   founder, founded, trades)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(HouseEvent, built, region, x, y, owner, sounds)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(ActiveEvent, serial, type, record, ticks_left, region, market,
                                   signpost, good, names)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(EventNotice, started, event)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(AdvanceEvent, kind, id, family)

namespace {

[[noreturn]] void corrupted(const std::string& what) {
    throw SaveError(SaveError::Kind::Corrupted, what);
}

void require(bool ok, const char* what) {
    if (!ok) corrupted(what);
}

}  // namespace

/// Reaches into the classes of a game to write and read what they hold. What is
/// read is checked for anything that would make the game look up something that
/// is not there.
struct SaveCodec {
    using json = nlohmann::json;

    // --- The map: only what play has changed ---

    static json write_region(const world::Region& region) {
        const int width = region.width();
        json paths = json::array();
        for (const int tile : region.changed_paths())
            paths.push_back({tile, region.connectivity_at(tile % width, tile / width)});
        json ground = json::array();
        for (const int tile : region.changed_ground())
            ground.push_back({tile, region.terrain_page(tile % width, tile / width)});
        return {{"id", region.id()},
                {"paths", std::move(paths)},
                {"ground", std::move(ground)},
                {"cleared", region.cleared_tiles()},
                {"buildings", region.buildings()},
                {"sites", region.sites()}};
    }

    static void read_region(const data::DataRegistry& registry, const json& j,
                            world::Region& region) {
        require(j.at("id").get<std::string>() == region.id(), "the regions do not match");
        const int width = region.width();
        const int tiles = width * region.height();
        const auto checked = [&](const json& value) {
            const int tile = value.get<int>();
            require(tile >= 0 && tile < tiles, "a tile is off the map");
            return tile;
        };

        std::unordered_map<int, world::TileConnectivity> paths;
        for (const json& entry : j.at("paths"))
            paths[checked(entry.at(0))] = entry.at(1).get<world::TileConnectivity>();
        region.set_connectivity(paths);
        for (const json& entry : j.at("ground")) {
            const int tile = checked(entry.at(0));
            region.set_ground(tile % width, tile / width, entry.at(1).get<int>() & 0x0f);
        }
        for (const json& entry : j.at("cleared")) {
            const int tile = checked(entry);
            region.clear_decorations(tile % width, tile / width);
        }
        region.remove_buildings([](const world::PlacedBuilding&) { return true; });
        for (const json& entry : j.at("buildings")) {
            auto b = entry.get<world::PlacedBuilding>();
            require(registry.buildings().count(b.id) != 0, "a building is of an unknown kind");
            require(region.contains(b.x, b.y) && b.width > 0 && b.height > 0 &&
                        region.contains(b.x + b.width - 1, b.y + b.height - 1),
                    "a building is off the map");
            region.add_building(std::move(b));
        }
        region.set_sites(j.at("sites").get<std::vector<world::BuildingSite>>());
    }

    static json write_market_names(const MarketNames& names) {
        return {{"taken", names.taken_}, {"spare", names.spare_names_taken_}};
    }

    static void read_market_names(const json& j, MarketNames& names) {
        j.at("taken").get_to(names.taken_);
        j.at("spare").get_to(names.spare_names_taken_);
    }

    // --- The economy ---

    static json write_economy(const Economy& e) {
        return {{"markets", e.markets_},           {"joined", e.joined_},
                {"seen", e.seen_},                 {"payments", e.payments_},
                {"house_events", e.house_events_}, {"idle", e.idle_},
                {"demands", e.demands_},
                {"last_number", e.last_number_}};
    }

    static void read_economy(const json& j, const world::World& world, Economy& e) {
        j.at("markets").get_to(e.markets_);
        j.at("joined").get_to(e.joined_);
        j.at("seen").get_to(e.seen_);
        j.at("payments").get_to(e.payments_);
        j.at("house_events").get_to(e.house_events_);
        j.at("idle").get_to(e.idle_);
        j.at("demands").get_to(e.demands_);
        j.at("last_number").get_to(e.last_number_);
        for (const Market& market : e.markets_)
            require(in_world(world, market.region), "a market is nowhere");
    }

    // --- Events ---

    static json write_events(const Events& e) {
        return {{"active", e.active_},
                {"notices", e.notices_},
                {"chance", e.chance_},
                {"last", e.last_type_},
                {"serial", e.serial_}};
    }

    static void read_events(const data::DataRegistry& registry, const json& j,
                            const world::World& world, Events& e) {
        j.at("active").get_to(e.active_);
        j.at("notices").get_to(e.notices_);
        // Null in a game saved before there were events.
        if (!j.at("chance").is_null()) j.at("chance").get_to(e.chance_);
        j.at("last").get_to(e.last_type_);
        j.at("serial").get_to(e.serial_);
        for (const ActiveEvent& event : e.active_) {
            registry.event(event.type);  // throws if unknown
            require((event.region == -1 || in_world(world, event.region)) &&
                        (!event.market || in_world(world, event.market->region)),
                    "an event is nowhere");
            require(event.good.empty() || registry.commodities().count(event.good) != 0,
                    "an event is about an unknown good");
        }
    }

    // --- Advances ---

    static json write_advances(const Advances& a) {
        json states = json::object();
        for (const auto& [id, state] : a.states_)
            states[id] = {{"stage", state.stage},
                          {"holder", state.holder},
                          {"ticks_left", state.ticks_left},
                          {"standing", state.standing}};
        return {{"states", std::move(states)},
                {"arrivals", a.arrivals_},
                {"events", a.events_},
                {"revision", a.revision_}};
    }

    static void read_advances(const json& j, Advances& a) {
        // Advances the game data has that the save does not keep their state
        // from a new game.
        for (const auto& [id, saved] : j.at("states").items()) {
            const auto found = a.states_.find(id);
            require(found != a.states_.end(), "an advance is unknown");
            Advances::State& state = found->second;
            saved.at("stage").get_to(state.stage);
            require(state.stage >= Advances::Stage::Waiting &&
                        state.stage <= Advances::Stage::Open,
                    "an advance is at no known stage");
            saved.at("holder").get_to(state.holder);
            saved.at("ticks_left").get_to(state.ticks_left);
            saved.at("standing").get_to(state.standing);
        }
        j.at("arrivals").get_to(a.arrivals_);
        j.at("events").get_to(a.events_);
        j.at("revision").get_to(a.revision_);
    }

    // --- Sales that score ---

    /// Each cell as `[region, family, tag, local, imported]`.
    static json write_sales(const SalesRecord& record) {
        json cells = json::array();
        for (const auto& [key, cell] : record.cells())
            cells.push_back(
                {std::get<0>(key), std::get<1>(key), std::get<2>(key), cell[0], cell[1]});
        return cells;
    }

    static void read_sales(const json& j, const world::World& world, SalesRecord& record) {
        std::map<SalesRecord::Key, SalesRecord::Cell> cells;
        for (const json& entry : j) {
            const int region = entry.at(0).get<int>();
            require(in_world(world, region), "a sale is nowhere");
            SalesRecord::Cell& cell =
                cells[{region, entry.at(1).get<int>(), entry.at(2).get<int>()}];
            for (std::size_t kind = 0; kind < cell.size(); ++kind)
                entry.at(3 + kind).get_to(cell[kind]);
        }
        record.set_cells(std::move(cells));
    }

    // --- Merchants and the bandits they meet ---

    static void read_merchants(const json& j, const data::DataRegistry& registry,
                               const world::World& world, std::vector<Merchant>& merchants) {
        j.get_to(merchants);
        for (const Merchant& m : merchants) {
            require(in_world(world, m.region), "a merchant is nowhere");
            require(!m.destination || in_world(world, m.destination->region),
                    "a merchant is bound nowhere");
            require(registry.transporters().count(m.transporter) != 0,
                    "a transporter is unknown");
            for (const std::string& guard : m.guards)
                require(registry.guards().count(guard) != 0, "a guard is unknown");
        }
    }

    static void read_encounters(const json& force, const json& pending,
                                const data::DataRegistry& registry, const GameSession& s,
                                Encounters& e) {
        // A signpost the save says nothing of keeps its usual force.
        for (const auto& [id, saved] : force.items())
            if (e.force_.count(id)) saved.get_to(e.force_[id]);
        pending.get_to(e.pending_);
        for (const PendingEncounter& encounter : e.pending_) {
            require(s.find_merchant(encounter.merchant) != nullptr,
                    "an encounter has no merchant");
            require(e.force_.count(encounter.signpost) != 0, "an encounter is nowhere");
            require(!encounter.bandits.empty(), "an encounter has no bandits");
            for (const std::string& bandit : encounter.bandits)
                require(registry.bandits().count(bandit) != 0, "a bandit is unknown");
        }
    }

    // --- The families ---

    static json write_players(const GameSession& s) {
        json players = json::array();
        for (std::size_t i = 0; i < s.players_.size(); ++i) {
            json player = s.players_[i];
            player["human"] = i == s.human_;
            player["routes"] = s.routes(s.players_[i].number);
            players.push_back(std::move(player));
        }
        return players;
    }

    static void read_players(const json& j, const world::World& world, GameSession& s) {
        int humans = 0;
        for (const json& saved : j) {
            const Player player = saved.get<Player>();
            require(player.number >= 1 && player.number <= Advances::kMaxFamilies,
                    "a family is unknown");
            require(player.kind >= FamilyKind::Human && player.kind <= FamilyKind::Idle &&
                        player.difficulty >= Difficulty::Easy &&
                        player.difficulty <= Difficulty::Hard,
                    "a family is played in no known way");
            if (saved.at("human").get<bool>()) {
                ++humans;
                s.human_ = s.players_.size();
            }
            saved.at("routes").get_to(s.routes_[player.number]);
            s.players_.push_back(player);
        }
        require(humans == 1, "there is not exactly one human family");
        for (const auto& [family, routes] : s.routes_)
            for (const Route& route : routes)
                for (const Stop& stop : route.stops)
                    require(!stop.market || in_world(world, stop.market->region),
                            "a stop is nowhere");
    }

    /// What each computer family remembers, as `[family, memory]` pairs.
    static json write_controllers(const GameSession& s) {
        std::map<int, json> memories = s.memories_;
        for (const auto& [family, controller] : s.controllers_)
            memories[family] = controller->save();
        return memories;
    }

    // --- The game ---

    static json write(const GameSession& s) {
        json regions = json::array();
        for (const world::Region& region : s.world_.regions())
            regions.push_back(write_region(region));
        json names = json::array();
        for (const MarketNames& n : s.market_names_) names.push_back(write_market_names(n));

        return {{"episode", s.episode_id_},
                {"preferences", s.preferences_},
                {"tick", s.tick_},
                {"pending_ms", s.pending_ms_},
                {"walk_ms", s.walk_ms_},
                {"animation_ms", s.animation_ms_},
                {"random", s.random_.state()},
                {"players", write_players(s)},
                {"technologies", s.technologies_},
                {"regions", std::move(regions)},
                {"market_names", std::move(names)},
                {"advances", write_advances(s.advances_)},
                {"economy", write_economy(s.economy_)},
                {"events", write_events(s.events_)},
                {"merchants", s.merchants_},
                {"sales", write_sales(s.sales_)},
                {"trade_events", s.trade_events_},
                {"seed", s.seed_},
                {"controllers", write_controllers(s)},
                {"bandit_force", s.encounters_.force_},
                {"encounters", s.encounters_.pending_}};
    }

    static std::unique_ptr<GameSession> read(const data::DataRegistry& registry, const json& j) {
        std::unique_ptr<GameSession> s(new GameSession);
        j.at("episode").get_to(s->episode_id_);
        const auto found = registry.episodes().find(s->episode_id_);
        require(found != registry.episodes().end(), "the episode is unknown");
        const data::Episode& episode = found->second;
        s->registry_ = &registry;
        s->populated_ = true;
        s->ticks_per_year_ = std::max(episode.ticks_per_year, 1);
        j.at("preferences").get_to(s->preferences_);
        j.at("tick").get_to(s->tick_);
        j.at("pending_ms").get_to(s->pending_ms_);
        j.at("walk_ms").get_to(s->walk_ms_);
        j.at("animation_ms").get_to(s->animation_ms_);
        s->random_.set_state(j.at("random").get<std::uint64_t>());

        s->world_ = world::World::load_episode(registry, s->episode_id_);
        const world::World& world = s->world_;
        const auto region_count = static_cast<std::size_t>(world.region_count());
        const json& regions = j.at("regions");
        const json& names = j.at("market_names");
        require(regions.size() == region_count && names.size() == region_count,
                "the number of regions is wrong");
        for (std::size_t i = 0; i < region_count; ++i) {
            read_region(registry, regions.at(i), s->world_.region(static_cast<int>(i)));
            read_market_names(names.at(i), s->market_names_.emplace_back(registry));
        }
        read_players(j.at("players"), world, *s);
        s->find_homes();
        j.at("seed").get_to(s->seed_);
        j.at("controllers").get_to(s->memories_);
        j.at("technologies").get_to(s->technologies_);

        std::vector<int> families;
        for (const Player& player : s->players_) families.push_back(player.number);
        s->advances_ =
            Advances(registry, episode, std::move(families), s->human().number);
        read_advances(j.at("advances"), s->advances_);
        s->economy_ = Economy(registry, s->episode_id_);
        read_economy(j.at("economy"), world, s->economy_);
        s->events_ = Events(registry, s->episode_id_);
        read_events(registry, j.at("events"), world, s->events_);
        read_merchants(j.at("merchants"), registry, world, s->merchants_);
        read_sales(j.at("sales"), world, s->sales_);
        s->encounters_ = Encounters(registry, s->episode_id_);
        read_encounters(j.at("bandit_force"), j.at("encounters"), registry, *s, s->encounters_);
        j.at("trade_events").get_to(s->trade_events_);
        for (const TradeEvent& e : s->trade_events_)
            require(s->find_merchant(e.merchant) != nullptr, "an event has no merchant");
        return s;
    }

private:
    static bool in_world(const world::World& world, int region) {
        return region >= 0 && region < world.region_count();
    }
};

const std::vector<SaveUpgrade>& save_upgrades() {
    static const std::vector<SaveUpgrade> upgrades = {
        // To 2: merchants travelling round by depots.
        {1,
         [](nlohmann::json& d) {
             for (auto& merchant : d["state"]["merchants"])
                 merchant["via"] = nlohmann::json::array();
         }},
        // To 3: events, among them civil war, whose losses are not heard.
        {2,
         [](nlohmann::json& d) {
             d["state"]["events"] = {{"active", nlohmann::json::array()},
                                     {"notices", nlohmann::json::array()},
                                     {"chance", nullptr},
                                     {"last", ""},
                                     {"serial", 0}};
             for (auto& event : d["state"]["economy"]["house_events"]) event["sounds"] = true;
         }},
        // To 4: bandits, and guards kept in the order they were hired, which
        // older saves do not tell.
        {3,
         [](nlohmann::json& d) {
             for (auto& merchant : d["state"]["merchants"]) {
                 nlohmann::json guards = nlohmann::json::array();
                 for (const auto& [id, count] : merchant["guards"].items())
                     for (int i = 0; i < count.get<int>(); ++i) guards.push_back(id);
                 merchant["guards"] = std::move(guards);
             }
             d["state"]["bandit_force"] = nlohmann::json::object();
             d["state"]["encounters"] = nlohmann::json::array();
         }},
        // To 5: gaining abilities. What a merchant earned before its last reset
        // was not kept.
        {4,
         [](nlohmann::json& d) {
             for (auto& merchant : d["state"]["merchants"]) {
                 merchant["lifetime_earnings"] = merchant["earnings"];
                 merchant["offer"] = nlohmann::json::array();
             }
             for (auto& event : d["state"]["trade_events"]) event["ability"] = -1;
         }},
        // To 6: games without random or historical events.
        {5,
         [](nlohmann::json& d) {
             d["state"]["events"]["random"] = true;
             d["state"]["events"]["historical"] = true;
         }},
        // To 7: every preference kept with the game, combat among them.
        {6,
         [](nlohmann::json& d) {
             nlohmann::json& events = d["state"]["events"];
             d["state"]["preferences"] = {{"combat", true},
                                          {"random_events", events["random"]},
                                          {"historical_events", events["historical"]}};
             events.erase("random");
             events.erase("historical");
         }},
        // To 8: game play tips can be turned off.
        {7, [](nlohmann::json& d) { d["state"]["preferences"]["tips"] = true; }},
        // To 9: whether tips show is the player's setting, not the game's.
        {8, [](nlohmann::json& d) { d["state"]["preferences"].erase("tips"); }},
        // To 10: trades counted by market. Older saves did not count them.
        {9,
         [](nlohmann::json& d) {
             for (auto& market : d["state"]["economy"]["markets"]) market["trades"] = 0;
         }},
        // To 11: scoring. Where the units about were made was not kept, so each
        // is taken to be from where it is, and no sale had been counted.
        {10,
         [](nlohmann::json& d) {
             for (auto& market : d["state"]["economy"]["markets"])
                 for (auto& good : market["goods"])
                     for (auto& offer : good["sellers"]) offer.push_back(market["region"]);
             for (auto& merchant : d["state"]["merchants"])
                 merchant["origins"] = nlohmann::json::object();
             d["state"]["sales"] = nlohmann::json::array();
         }},
        // To 12: a merchant's cargo is kept as the region each unit was made in,
        // and sales no longer count what left a region. A unit with no region is
        // taken to be from where the merchant is, and the oldest.
        {11,
         [](nlohmann::json& d) {
             for (auto& merchant : d["state"]["merchants"]) {
                 nlohmann::json cargo = nlohmann::json::object();
                 for (const auto& [good, count] : merchant["cargo"].items()) {
                     nlohmann::json regions =
                         merchant["origins"].value(good, nlohmann::json::array());
                     const auto units = static_cast<std::size_t>(std::max(count.get<int>(), 0));
                     while (regions.size() > units) regions.erase(regions.size() - 1);
                     while (regions.size() < units)
                         regions.insert(regions.begin(), merchant["region"]);
                     if (units > 0) cargo[good] = std::move(regions);
                 }
                 merchant["cargo"] = std::move(cargo);
                 merchant.erase("origins");
             }
             for (auto& cell : d["state"]["sales"]) cell.erase(5);
         }},
        // To 13: computer families. In older games the other families do
        // nothing, and the headquarters is no longer kept.
        {12,
         [](nlohmann::json& d) {
             for (auto& player : d["state"]["players"]) {
                 player["kind"] = player["human"].get<bool>() ? FamilyKind::Human
                                                              : FamilyKind::Idle;
                 player["difficulty"] = Difficulty::Medium;
             }
             d["state"].erase("home");
             d["state"]["seed"] = 0;
             d["state"]["controllers"] = nlohmann::json::array();
         }},
    };
    return upgrades;
}

void upgrade_save(nlohmann::json& document, const std::vector<SaveUpgrade>& upgrades,
                  int current) {
    int version = document.at("version").get<int>();
    if (version > current)
        throw SaveError(SaveError::Kind::TooNew,
                        "saved by a later version of the game (save version " +
                            std::to_string(version) + ")");
    while (version < current) {
        const auto step = std::find_if(upgrades.begin(), upgrades.end(),
                                       [&](const SaveUpgrade& u) { return u.from == version; });
        if (step == upgrades.end() || !step->apply)
            throw SaveError(SaveError::Kind::Incompatible,
                            "saves of version " + std::to_string(version) +
                                " can no longer be loaded");
        step->apply(document);
        document["version"] = ++version;
    }
}

void describe(SaveInfo& info, const GameSession& session) {
    info.episode_id = session.episode_id();
    info.family = session.human().family;
    info.year = session.year();
}

nlohmann::json write_state(const GameSession& session) { return SaveCodec::write(session); }

std::unique_ptr<GameSession> read_state(const data::DataRegistry& registry,
                                        const nlohmann::json& state) {
    try {
        return SaveCodec::read(registry, state);
    } catch (const SaveError&) {
        throw;
    } catch (const std::exception& e) {
        corrupted(e.what());
    }
}

namespace {
constexpr const char* kFormatName = "opente-save";
}

std::string encode_save(const SaveDocument& d) {
    const nlohmann::json document = {
        {"format", kFormatName},
        {"version", kSaveFormatVersion},
        {"info",
         {{"id", d.info.id},
          {"name", d.info.name},
          {"revision", d.info.revision},
          {"saved_at", d.info.saved_at},
          {"episode", d.info.episode_id},
          {"family", d.info.family},
          {"year", d.info.year},
          {"game_data_version", data::kGameDataFormatVersion}}},
        {"state", d.state},
        {"view", d.view}};
    // Names from the game data may not be valid UTF-8; such bytes are replaced
    // rather than stopping the save.
    return document.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

SaveDocument decode_save(const std::string& text) {
    try {
        nlohmann::json document = nlohmann::json::parse(text);
        require(document.at("format").get<std::string>() == kFormatName, "not a saved game");
        upgrade_save(document, save_upgrades(), kSaveFormatVersion);

        SaveDocument out;
        const nlohmann::json& info = document.at("info");
        info.at("id").get_to(out.info.id);
        info.at("name").get_to(out.info.name);
        info.at("revision").get_to(out.info.revision);
        info.at("saved_at").get_to(out.info.saved_at);
        info.at("episode").get_to(out.info.episode_id);
        info.at("family").get_to(out.info.family);
        info.at("year").get_to(out.info.year);
        out.state = std::move(document.at("state"));
        out.view = std::move(document.at("view"));
        return out;
    } catch (const SaveError&) {
        throw;
    } catch (const std::exception& e) {
        corrupted(e.what());
    }
}

}  // namespace opente::sim
