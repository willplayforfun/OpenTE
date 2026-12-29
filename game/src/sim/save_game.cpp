#include "sim/save_game.h"

#include <algorithm>
#include <utility>

#include "world/world.h"

// How each type is written. These are found by argument-dependent lookup, so
// each sits in the namespace of its type.

namespace opente::world {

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

static void to_json(nlohmann::json& j, const PlacedBuilding& b) {
    j = {{"id", b.id},         {"x", b.x},           {"y", b.y},
         {"width", b.width},   {"height", b.height}, {"radius", b.radius},
         {"owner", b.owner},   {"rotation", b.rotation}, {"name", b.name}};
}
static void from_json(const nlohmann::json& j, PlacedBuilding& b) {
    j.at("id").get_to(b.id);
    j.at("x").get_to(b.x);
    j.at("y").get_to(b.y);
    j.at("width").get_to(b.width);
    j.at("height").get_to(b.height);
    j.at("radius").get_to(b.radius);
    j.at("owner").get_to(b.owner);
    j.at("rotation").get_to(b.rotation);
    j.at("name").get_to(b.name);
}

// `from_json` for a site is the map loader's.
static void to_json(nlohmann::json& j, const BuildingSite& s) {
    j = {{"group", s.group},       {"culture", s.culture}, {"spec", s.spec},
         {"rotation", s.rotation}, {"x", s.x},             {"y", s.y}};
}

}  // namespace opente::world

namespace opente::sim {

namespace {

[[noreturn]] void corrupted(const std::string& what) {
    throw SaveError(SaveError::Kind::Corrupted, what);
}

void require(bool ok, const char* what) {
    if (!ok) corrupted(what);
}

template <class T>
nlohmann::json optional_json(const std::optional<T>& value) {
    return value ? nlohmann::json(*value) : nlohmann::json(nullptr);
}

template <class T>
std::optional<T> optional_of(const nlohmann::json& j) {
    if (j.is_null()) return std::nullopt;
    return j.get<T>();
}

}  // namespace

static void to_json(nlohmann::json& j, const Player& p) {
    j = {{"family", p.family}, {"region", p.region}, {"colour", p.colour},
         {"money", p.money},   {"number", p.number}};
}
static void from_json(const nlohmann::json& j, Player& p) {
    j.at("family").get_to(p.family);
    j.at("region").get_to(p.region);
    j.at("colour").get_to(p.colour);
    j.at("money").get_to(p.money);
    j.at("number").get_to(p.number);
}

static void to_json(nlohmann::json& j, const MarketRef& m) { j = {m.region, m.x, m.y}; }
static void from_json(const nlohmann::json& j, MarketRef& m) {
    j.at(0).get_to(m.region);
    j.at(1).get_to(m.x);
    j.at(2).get_to(m.y);
}

static void to_json(nlohmann::json& j, const Stop& s) {
    j = {{"market", optional_json(s.market)},
         {"transporter", s.transporter},
         {"cargo", s.cargo},
         {"guards", s.guards}};
}
static void from_json(const nlohmann::json& j, Stop& s) {
    s.market = optional_of<MarketRef>(j.at("market"));
    j.at("transporter").get_to(s.transporter);
    j.at("cargo").get_to(s.cargo);
    j.at("guards").get_to(s.guards);
}

static void to_json(nlohmann::json& j, const Route& r) {
    j = {{"name", r.name}, {"stops", r.stops}};
}
static void from_json(const nlohmann::json& j, Route& r) {
    j.at("name").get_to(r.name);
    j.at("stops").get_to(r.stops);
}

static void to_json(nlohmann::json& j, const Order& o) {
    j = {{"stop", o.stop}, {"active", o.active}, {"waited", o.waited}};
}
static void from_json(const nlohmann::json& j, Order& o) {
    j.at("stop").get_to(o.stop);
    j.at("active").get_to(o.active);
    j.at("waited").get_to(o.waited);
}

static void to_json(nlohmann::json& j, const Destination& d) {
    j = {{"region", d.region}, {"tile", d.tile}};
}
static void from_json(const nlohmann::json& j, Destination& d) {
    j.at("region").get_to(d.region);
    j.at("tile").get_to(d.tile);
}

static void to_json(nlohmann::json& j, const Stay& s) {
    j = {{"x", s.x}, {"y", s.y}, {"width", s.width}, {"height", s.height},
         {"signpost", s.signpost}};
}
static void from_json(const nlohmann::json& j, Stay& s) {
    j.at("x").get_to(s.x);
    j.at("y").get_to(s.y);
    j.at("width").get_to(s.width);
    j.at("height").get_to(s.height);
    j.at("signpost").get_to(s.signpost);
}

static void to_json(nlohmann::json& j, const Hop& h) {
    j = {{"market", optional_json(h.market)}, {"signpost", h.signpost}};
}
static void from_json(const nlohmann::json& j, Hop& h) {
    h.market = optional_of<MarketRef>(j.at("market"));
    j.at("signpost").get_to(h.signpost);
}

static void to_json(nlohmann::json& j, const Merchant& m) {
    j = {{"via", m.via},
         {"name", m.name},
         {"owner", m.owner},
         {"roster_index", m.roster_index},
         {"transporter", m.transporter},
         {"abilities", m.abilities},
         {"route", m.route},
         {"orders", m.orders},
         {"cargo", m.cargo},
         {"guards", m.guards},
         {"earnings", m.earnings},
         {"lifetime_earnings", m.lifetime_earnings},
         {"offer", m.offer},
         {"region", m.region},
         {"x", m.x},
         {"y", m.y},
         {"direction", m.direction},
         {"frame", m.frame},
         {"tile", m.tile},
         {"inside", optional_json(m.inside)},
         {"destination", optional_json(m.destination)},
         {"crossing", m.crossing},
         {"crossing_ticks", m.crossing_ticks},
         {"path", m.path},
         {"next_point", m.next_point},
         {"speed", m.speed},
         {"step_x", m.step_x},
         {"step_y", m.step_y},
         {"steps_left", m.steps_left}};
}
static void from_json(const nlohmann::json& j, Merchant& m) {
    j.at("name").get_to(m.name);
    j.at("owner").get_to(m.owner);
    j.at("roster_index").get_to(m.roster_index);
    j.at("transporter").get_to(m.transporter);
    j.at("abilities").get_to(m.abilities);
    j.at("route").get_to(m.route);
    j.at("orders").get_to(m.orders);
    j.at("via").get_to(m.via);
    j.at("cargo").get_to(m.cargo);
    j.at("guards").get_to(m.guards);
    j.at("earnings").get_to(m.earnings);
    j.at("lifetime_earnings").get_to(m.lifetime_earnings);
    j.at("offer").get_to(m.offer);
    j.at("region").get_to(m.region);
    j.at("x").get_to(m.x);
    j.at("y").get_to(m.y);
    j.at("direction").get_to(m.direction);
    j.at("frame").get_to(m.frame);
    j.at("tile").get_to(m.tile);
    m.inside = optional_of<Stay>(j.at("inside"));
    m.destination = optional_of<Destination>(j.at("destination"));
    j.at("crossing").get_to(m.crossing);
    j.at("crossing_ticks").get_to(m.crossing_ticks);
    j.at("path").get_to(m.path);
    j.at("next_point").get_to(m.next_point);
    j.at("speed").get_to(m.speed);
    j.at("step_x").get_to(m.step_x);
    j.at("step_y").get_to(m.step_y);
    j.at("steps_left").get_to(m.steps_left);
}

static void to_json(nlohmann::json& j, const Line& l) {
    j = {{"commodity", l.commodity}, {"on", l.on},           {"countdown", l.countdown},
         {"duration", l.duration},   {"missing", l.missing}, {"automatic", l.automatic}};
}
static void from_json(const nlohmann::json& j, Line& l) {
    j.at("commodity").get_to(l.commodity);
    j.at("on").get_to(l.on);
    j.at("countdown").get_to(l.countdown);
    j.at("duration").get_to(l.duration);
    j.at("missing").get_to(l.missing);
    j.at("automatic").get_to(l.automatic);
}

static void to_json(nlohmann::json& j, const Member& m) {
    j = {{"number", m.number},         {"x", m.x},       {"y", m.y},
         {"id", m.id},                 {"owner", m.owner}, {"cash", m.cash},
         {"countdowns", m.countdowns}, {"lines", m.lines}, {"waiting", m.waiting}};
}
static void from_json(const nlohmann::json& j, Member& m) {
    j.at("number").get_to(m.number);
    j.at("x").get_to(m.x);
    j.at("y").get_to(m.y);
    j.at("id").get_to(m.id);
    j.at("owner").get_to(m.owner);
    j.at("cash").get_to(m.cash);
    j.at("countdowns").get_to(m.countdowns);
    j.at("lines").get_to(m.lines);
    j.at("waiting").get_to(m.waiting);
}

static void to_json(nlohmann::json& j, const Offer& o) { j = {o.seller, o.owner}; }
static void from_json(const nlohmann::json& j, Offer& o) {
    j.at(0).get_to(o.seller);
    j.at(1).get_to(o.owner);
}

static void to_json(nlohmann::json& j, const MarketGood& g) {
    j = {{"base", g.base},
         {"price", g.price},
         {"pool", g.pool},
         {"workshop_want", g.workshop_want},
         {"merchant_want", g.merchant_want},
         {"demand_cap_units", g.demand_cap_units},
         {"sellers", g.sellers},
         {"buyers", g.buyers},
         {"history", g.history},
         {"since", g.since},
         {"demand", g.demand},
         {"quiet_ticks", g.quiet_ticks},
         {"pool_before", g.pool_before}};
}
static void from_json(const nlohmann::json& j, MarketGood& g) {
    j.at("base").get_to(g.base);
    j.at("price").get_to(g.price);
    j.at("pool").get_to(g.pool);
    j.at("workshop_want").get_to(g.workshop_want);
    j.at("merchant_want").get_to(g.merchant_want);
    j.at("demand_cap_units").get_to(g.demand_cap_units);
    j.at("sellers").get_to(g.sellers);
    j.at("buyers").get_to(g.buyers);
    j.at("history").get_to(g.history);
    j.at("since").get_to(g.since);
    j.at("demand").get_to(g.demand);
    j.at("quiet_ticks").get_to(g.quiet_ticks);
    j.at("pool_before").get_to(g.pool_before);
}

static void to_json(nlohmann::json& j, const Market& m) {
    j = {{"region", m.region},     {"x", m.x},
         {"y", m.y},               {"id", m.id},
         {"members", m.members},   {"goods", m.goods},
         {"dwellings", m.dwellings}, {"check_in", m.check_in},
         {"founder", m.founder},   {"founded", m.founded}};
}
static void from_json(const nlohmann::json& j, Market& m) {
    j.at("region").get_to(m.region);
    j.at("x").get_to(m.x);
    j.at("y").get_to(m.y);
    j.at("id").get_to(m.id);
    j.at("members").get_to(m.members);
    j.at("goods").get_to(m.goods);
    j.at("dwellings").get_to(m.dwellings);
    j.at("check_in").get_to(m.check_in);
    j.at("founder").get_to(m.founder);
    j.at("founded").get_to(m.founded);
}

static void to_json(nlohmann::json& j, const HouseEvent& e) {
    j = {{"built", e.built}, {"region", e.region}, {"x", e.x},
         {"y", e.y},         {"owner", e.owner},   {"sounds", e.sounds}};
}
static void from_json(const nlohmann::json& j, HouseEvent& e) {
    j.at("built").get_to(e.built);
    j.at("region").get_to(e.region);
    j.at("x").get_to(e.x);
    j.at("y").get_to(e.y);
    j.at("owner").get_to(e.owner);
    e.sounds = j.value("sounds", true);
}

static void to_json(nlohmann::json& j, const ActiveEvent& e) {
    j = {{"serial", e.serial},
         {"type", e.type},
         {"record", e.record},
         {"ticks_left", e.ticks_left},
         {"region", e.region},
         {"market", optional_json(e.market)},
         {"signpost", e.signpost},
         {"good", e.good},
         {"names", e.names}};
}
static void from_json(const nlohmann::json& j, ActiveEvent& e) {
    j.at("serial").get_to(e.serial);
    j.at("type").get_to(e.type);
    j.at("record").get_to(e.record);
    j.at("ticks_left").get_to(e.ticks_left);
    j.at("region").get_to(e.region);
    e.market = optional_of<MarketRef>(j.at("market"));
    j.at("signpost").get_to(e.signpost);
    j.at("good").get_to(e.good);
    j.at("names").get_to(e.names);
}

static void to_json(nlohmann::json& j, const EventNotice& n) {
    j = {{"started", n.started}, {"event", n.event}};
}
static void from_json(const nlohmann::json& j, EventNotice& n) {
    j.at("started").get_to(n.started);
    j.at("event").get_to(n.event);
}

static void to_json(nlohmann::json& j, const TradeEvent& e) {
    j = {{"kind", static_cast<int>(e.kind)},
         {"merchant", e.merchant},
         {"market", e.market},
         {"route", e.route},
         {"ability", e.ability}};
}
static void from_json(const nlohmann::json& j, TradeEvent& e) {
    j.at("ability").get_to(e.ability);
    e.kind = static_cast<TradeEvent::Kind>(j.at("kind").get<int>());
    j.at("merchant").get_to(e.merchant);
    j.at("market").get_to(e.market);
    j.at("route").get_to(e.route);
}

static void to_json(nlohmann::json& j, const AdvanceEvent& e) {
    j = {{"kind", static_cast<int>(e.kind)}, {"id", e.id}, {"family", e.family}};
}
static void from_json(const nlohmann::json& j, AdvanceEvent& e) {
    e.kind = static_cast<AdvanceEvent::Kind>(j.at("kind").get<int>());
    j.at("id").get_to(e.id);
    j.at("family").get_to(e.family);
}

/// Reaches into the classes of a game to write and read what they hold.
struct SaveCodec {
    // --- The map: only what play has changed ---

    static nlohmann::json write_region(const world::Region& region) {
        const int width = region.width();
        nlohmann::json paths = nlohmann::json::array();
        for (const int tile : region.changed_paths())
            paths.push_back({tile, region.connectivity_at(tile % width, tile / width)});
        nlohmann::json ground = nlohmann::json::array();
        for (const int tile : region.changed_ground())
            ground.push_back({tile, region.terrain_page(tile % width, tile / width)});
        return {{"id", region.id()},
                {"paths", std::move(paths)},
                {"ground", std::move(ground)},
                {"cleared", region.cleared_tiles()},
                {"buildings", region.buildings()},
                {"sites", region.sites()}};
    }

    static void read_region(const data::DataRegistry& registry, const nlohmann::json& j,
                            world::Region& region) {
        require(j.at("id").get<std::string>() == region.id(), "the regions do not match");
        const int width = region.width();
        const int tiles = width * region.height();
        const auto checked = [&](const nlohmann::json& value) {
            const int tile = value.get<int>();
            require(tile >= 0 && tile < tiles, "a tile is off the map");
            return tile;
        };

        std::unordered_map<int, world::TileConnectivity> paths;
        for (const nlohmann::json& entry : j.at("paths"))
            paths[checked(entry.at(0))] = entry.at(1).get<world::TileConnectivity>();
        region.set_connectivity(paths);
        for (const nlohmann::json& entry : j.at("ground")) {
            const int tile = checked(entry.at(0));
            region.set_ground(tile % width, tile / width, entry.at(1).get<int>() & 0x0f);
        }
        for (const nlohmann::json& entry : j.at("cleared")) {
            const int tile = checked(entry);
            region.clear_decorations(tile % width, tile / width);
        }
        region.remove_buildings([](const world::PlacedBuilding&) { return true; });
        for (const nlohmann::json& entry : j.at("buildings")) {
            auto b = entry.get<world::PlacedBuilding>();
            require(registry.buildings().count(b.id) != 0, "a building is of an unknown kind");
            require(region.contains(b.x, b.y) && b.width > 0 && b.height > 0 &&
                        region.contains(b.x + b.width - 1, b.y + b.height - 1),
                    "a building is off the map");
            region.add_building(std::move(b));
        }
        region.set_sites(j.at("sites").get<std::vector<world::BuildingSite>>());
    }

    // --- The economy ---

    static nlohmann::json write_economy(const Economy& e) {
        return {{"markets", e.markets_}, {"joined", e.joined_},
                {"seen", e.seen_},       {"payments", e.payments_},
                {"house_events", e.house_events_}, {"idle", e.idle_},
                {"demands", e.demands_}, {"player", e.player_},
                {"last_number", e.last_number_}};
    }

    static void read_economy(const nlohmann::json& j, Economy& e) {
        j.at("markets").get_to(e.markets_);
        j.at("joined").get_to(e.joined_);
        j.at("seen").get_to(e.seen_);
        j.at("payments").get_to(e.payments_);
        j.at("house_events").get_to(e.house_events_);
        j.at("idle").get_to(e.idle_);
        j.at("demands").get_to(e.demands_);
        j.at("player").get_to(e.player_);
        j.at("last_number").get_to(e.last_number_);
    }

    // --- Events ---

    static nlohmann::json write_events(const Events& e) {
        return {{"active", e.active_}, {"notices", e.notices_}, {"chance", e.chance_},
                {"last", e.last_type_}, {"serial", e.serial_},
                {"random", e.random_on_}, {"historical", e.historical_on_}};
    }

    static void read_events(const data::DataRegistry& registry, const nlohmann::json& j,
                            int region_count, Events& e) {
        j.at("active").get_to(e.active_);
        j.at("notices").get_to(e.notices_);
        // Null in a game saved before there were events.
        if (!j.at("chance").is_null()) j.at("chance").get_to(e.chance_);
        j.at("last").get_to(e.last_type_);
        j.at("serial").get_to(e.serial_);
        j.at("random").get_to(e.random_on_);
        j.at("historical").get_to(e.historical_on_);
        for (const ActiveEvent& event : e.active_) {
            registry.event(event.type);  // throws if unknown
            require(event.region >= -1 && event.region < region_count &&
                        (!event.market || (event.market->region >= 0 &&
                                           event.market->region < region_count)),
                    "an event is nowhere");
            require(event.good.empty() || registry.commodities().count(event.good) != 0,
                    "an event is about an unknown good");
        }
    }

    // --- Advances ---

    static nlohmann::json write_advances(const Advances& a) {
        nlohmann::json states = nlohmann::json::object();
        for (const auto& [id, state] : a.states_) {
            std::array<int, Advances::kMaxFamilies + 1> standing{};
            for (std::size_t i = 0; i < standing.size(); ++i)
                standing[i] = static_cast<int>(state.standing[i]);
            states[id] = {{"stage", static_cast<int>(state.stage)},
                          {"holder", state.holder},
                          {"ticks_left", state.ticks_left},
                          {"standing", standing}};
        }
        return {{"states", std::move(states)},
                {"arrivals", a.arrivals_},
                {"events", a.events_},
                {"revision", a.revision_}};
    }

    static void read_advances(const nlohmann::json& j, Advances& a) {
        // Advances the game data has that the save does not keep their state
        // from a new game.
        for (const auto& [id, saved] : j.at("states").items()) {
            const auto found = a.states_.find(id);
            require(found != a.states_.end(), "an advance is unknown");
            Advances::State& state = found->second;
            const int stage = saved.at("stage").get<int>();
            require(stage >= 0 && stage <= static_cast<int>(Advances::Stage::Open),
                    "an advance is at no known stage");
            state.stage = static_cast<Advances::Stage>(stage);
            saved.at("holder").get_to(state.holder);
            saved.at("ticks_left").get_to(state.ticks_left);
            const auto standing =
                saved.at("standing").get<std::array<int, Advances::kMaxFamilies + 1>>();
            for (std::size_t i = 0; i < standing.size(); ++i)
                state.standing[i] = static_cast<Standing>(standing[i]);
        }
        j.at("arrivals").get_to(a.arrivals_);
        j.at("events").get_to(a.events_);
        j.at("revision").get_to(a.revision_);
    }

    // --- The game ---

    static nlohmann::json write(const GameSession& s) {
        nlohmann::json players = nlohmann::json::array();
        for (std::size_t i = 0; i < s.players_.size(); ++i) {
            const bool human = i == s.human_;
            nlohmann::json player = s.players_[i];
            player["human"] = human;
            // Only a human family draws up routes.
            player["routes"] = human ? nlohmann::json(s.routes_) : nlohmann::json::array();
            players.push_back(std::move(player));
        }
        nlohmann::json regions = nlohmann::json::array();
        for (const world::Region& region : s.world_.regions())
            regions.push_back(write_region(region));
        nlohmann::json encounters = nlohmann::json::array();
        for (const PendingEncounter& e : s.encounters_)
            encounters.push_back({{"merchant", e.merchant},
                                  {"signpost", e.signpost},
                                  {"bandits", e.bandits}});
        nlohmann::json names = nlohmann::json::array();
        for (const MarketNames& n : s.market_names_)
            names.push_back({{"taken", n.taken_}, {"spare", n.spare_names_taken_}});

        return {{"episode", s.episode_id_},
                {"tick", s.tick_},
                {"pending_ms", s.pending_ms_},
                {"walk_ms", s.walk_ms_},
                {"animation_ms", s.animation_ms_},
                {"random", s.random_.state()},
                {"players", std::move(players)},
                {"home", {{"region", s.home_.region}, {"x", s.home_.x}, {"y", s.home_.y}}},
                {"technologies", s.technologies_},
                {"regions", std::move(regions)},
                {"market_names", std::move(names)},
                {"advances", write_advances(s.advances_)},
                {"economy", write_economy(s.economy_)},
                {"events", write_events(s.events_)},
                {"merchants", s.merchants_},
                {"trade_events", s.trade_events_},
                {"bandit_force", s.bandit_force_},
                {"encounters", std::move(encounters)}};
    }

    static std::unique_ptr<GameSession> read(const data::DataRegistry& registry,
                                             const nlohmann::json& j) {
        std::unique_ptr<GameSession> s(new GameSession);
        j.at("episode").get_to(s->episode_id_);
        const auto episode = registry.episodes().find(s->episode_id_);
        require(episode != registry.episodes().end(), "the episode is unknown");
        s->registry_ = &registry;
        s->populated_ = true;
        s->ticks_per_year_ = std::max(episode->second.ticks_per_year, 1);
        j.at("tick").get_to(s->tick_);
        j.at("pending_ms").get_to(s->pending_ms_);
        j.at("walk_ms").get_to(s->walk_ms_);
        j.at("animation_ms").get_to(s->animation_ms_);
        s->random_.set_state(j.at("random").get<std::uint64_t>());

        std::vector<int> families;
        int humans = 0;
        for (const nlohmann::json& player : j.at("players")) {
            const Player p = player.get<Player>();
            require(p.number >= 1 && p.number <= Advances::kMaxFamilies, "a family is unknown");
            if (player.at("human").get<bool>()) {
                ++humans;
                s->human_ = s->players_.size();
                player.at("routes").get_to(s->routes_);
            }
            families.push_back(p.number);
            s->players_.push_back(p);
        }
        require(humans == 1, "there is not exactly one human family");

        s->world_ = world::World::load_episode(registry, s->episode_id_);
        const int region_count = s->world_.region_count();
        const nlohmann::json& regions = j.at("regions");
        const nlohmann::json& names = j.at("market_names");
        require(static_cast<int>(regions.size()) == region_count &&
                    static_cast<int>(names.size()) == region_count,
                "the number of regions is wrong");
        for (int i = 0; i < region_count; ++i) {
            const auto n = static_cast<std::size_t>(i);
            read_region(registry, regions.at(n), s->world_.region(i));
            MarketNames& market_names = s->market_names_.emplace_back(registry);
            names.at(n).at("taken").get_to(market_names.taken_);
            names.at(n).at("spare").get_to(market_names.spare_names_taken_);
        }

        const auto in_world = [&](int region) { return region >= 0 && region < region_count; };
        const nlohmann::json& home = j.at("home");
        home.at("region").get_to(s->home_.region);
        home.at("x").get_to(s->home_.x);
        home.at("y").get_to(s->home_.y);
        require(in_world(s->home_.region), "the headquarters is nowhere");
        j.at("technologies").get_to(s->technologies_);

        s->advances_ = Advances(registry, episode->second, std::move(families),
                                s->human().number);
        read_advances(j.at("advances"), s->advances_);
        s->economy_ = Economy(registry, s->episode_id_);
        read_economy(j.at("economy"), s->economy_);
        for (const Market& market : s->economy_.markets_)
            require(in_world(market.region), "a market is nowhere");
        s->events_ = Events(registry, s->episode_id_);
        read_events(registry, j.at("events"), region_count, s->events_);

        j.at("merchants").get_to(s->merchants_);
        for (const Merchant& m : s->merchants_) {
            require(in_world(m.region), "a merchant is nowhere");
            require(!m.destination || in_world(m.destination->region),
                    "a merchant is bound nowhere");
            require(registry.transporters().count(m.transporter) != 0,
                    "a transporter is unknown");
            for (const std::string& guard : m.guards)
                require(registry.guards().count(guard) != 0, "a guard is unknown");
        }
        // A signpost the save says nothing of has its usual force.
        s->raise_bandits();
        for (const auto& [id, force] : j.at("bandit_force").items())
            if (s->bandit_force_.count(id)) force.get_to(s->bandit_force_[id]);
        for (const nlohmann::json& saved : j.at("encounters")) {
            PendingEncounter e;
            saved.at("merchant").get_to(e.merchant);
            saved.at("signpost").get_to(e.signpost);
            saved.at("bandits").get_to(e.bandits);
            require(s->find_merchant(e.merchant) != nullptr, "an encounter has no merchant");
            require(s->bandit_force_.count(e.signpost) != 0, "an encounter is nowhere");
            require(!e.bandits.empty(), "an encounter has no bandits");
            for (const std::string& bandit : e.bandits)
                require(registry.bandits().count(bandit) != 0, "a bandit is unknown");
            s->encounters_.push_back(std::move(e));
        }
        for (const Route& route : s->routes_)
            for (const Stop& stop : route.stops)
                require(!stop.market || in_world(stop.market->region), "a stop is nowhere");
        j.at("trade_events").get_to(s->trade_events_);
        for (const TradeEvent& e : s->trade_events_)
            require(s->find_merchant(e.merchant) != nullptr, "an event has no merchant");
        return s;
    }
};

const std::vector<SaveUpgrade>& save_upgrades() {
    static const std::vector<SaveUpgrade> upgrades = {
        // 2: merchants travelling round by depots.
        {1,
         [](nlohmann::json& d) {
             for (auto& merchant : d["state"]["merchants"])
                 merchant["via"] = nlohmann::json::array();
         }},
        // 3: events.
        {2,
         [](nlohmann::json& d) {
             d["state"]["events"] = {{"active", nlohmann::json::array()},
                                     {"notices", nlohmann::json::array()},
                                     {"chance", nullptr},
                                     {"last", ""},
                                     {"serial", 0}};
         }},
        // 4: bandits, and guards kept in the order they were hired, which older
        // saves do not tell.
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
        // 5: gaining abilities. What a merchant earned before its last reset
        // was not kept.
        {4,
         [](nlohmann::json& d) {
             for (auto& merchant : d["state"]["merchants"]) {
                 merchant["lifetime_earnings"] = merchant["earnings"];
                 merchant["offer"] = nlohmann::json::array();
             }
             for (auto& event : d["state"]["trade_events"]) event["ability"] = -1;
         }},
        // 6: games without random or historical events.
        {5,
         [](nlohmann::json& d) {
             d["state"]["events"]["random"] = true;
             d["state"]["events"]["historical"] = true;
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
