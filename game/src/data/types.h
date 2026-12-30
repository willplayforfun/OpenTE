#pragma once

// Typed structs for `game_data/tables/*.json`, populated via nlohmann::json
// `from_json` overloads. See `spec/data-model.md` ("Table catalog",
// "Loader design (C++)") for the schema these mirror.
//
// References to other tables (building ids, commodity ids, ...) are kept as
// plain `std::string` ids, not resolved pointers/indices -- see
// data-model.md's "Cross-reference resolution".

#include <nlohmann/json.hpp>

#include <array>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "data/json_util.h"

namespace opente::data {

// --- commodities.json -------------------------------------------------

struct Commodity {
    std::string name;
    int base_price = 0;
    bool food = false;
    bool luxury = false;
    bool military = false;
    bool medicine = false;
};

inline void from_json(const nlohmann::json& j, Commodity& c) {
    c.name = json_string_or(j, "name", "");
    c.base_price = j.value("base", 0);
    c.food = j.value("food", 0) != 0;
    c.luxury = j.value("luxu", 0) != 0;
    c.military = j.value("mili", 0) != 0;
    c.medicine = j.value("medi", 0) != 0;
}

// --- buildings.json ------------------------------------------------------

struct Footprint {
    int width = 1;
    int height = 1;
};

inline void from_json(const nlohmann::json& j, Footprint& f) {
    f.width = j.value("width", 1);
    f.height = j.value("height", 1);
}

struct Building {
    std::string name;
    std::string desc;
    std::string culture_set;
    int build_cost = 0;
    Footprint footprint;
    std::string category;  // see json_to_string_any: source field is int or 4cc
    std::string type;
    bool military = false;
    bool religion = false;
    // Units of each demanded good that money in a market can build up to.
    int demand_units = 0;
    std::optional<std::string> look;
    std::string default_sprite;  // sprites.default
    int exclusion_shape_id = 0;  // 0=none; 4/6/8/10 for market tiers 1-4
    bool aqua = false;           // stands partly in water (defa.aqua)
    std::array<int, 3> color{};  // Region Map / map key RGB (defa redd/gree/blue)
    std::string dirt;            // ground a resource building lays: "bldg"/"reso"/"none"
    std::string anim;            // the animation script it names, if any
    // Where ownership flags stand, in pixels from the building's anchor point.
    std::vector<std::array<int, 2>> flags;

    /// Whether transporters come and go by it. A headquarters is of the same
    /// type but takes in none.
    bool is_depot() const { return type == "bdep" && category != "none"; }
};

inline void from_json(const nlohmann::json& j, Building& b) {
    j.at("name").get_to(b.name);
    j.at("desc").get_to(b.desc);
    j.at("culture_set").get_to(b.culture_set);
    b.build_cost = j.value("build_cost", 0);
    j.at("footprint").get_to(b.footprint);
    b.category = json_to_string_any(j.at("category"));
    b.type = json_to_string_any(j.at("type"));
    b.demand_units = j.value("demand_units", 0);
    b.military = j.value("military", false);
    b.religion = j.value("religion", false);
    if (j.at("look").is_null()) {
        b.look = std::nullopt;
    } else {
        b.look = j.at("look").get<std::string>();
    }
    b.default_sprite = j.at("sprites").value("default", "");
    b.aqua = j.value("aqua", false);
    b.color = j.value("color", std::array<int, 3>{});
    b.dirt = json_string_or(j, "dirt", "");
    b.anim = json_string_or(j, "anim", "");
    b.flags = j.value("flags", std::vector<std::array<int, 2>>{});
    if (b.type == "mark") {
        try {
            const int tier = std::stoi(b.category);  // "1"→4, "2"→6, "3"→8, "4"→10
            b.exclusion_shape_id = tier * 2 + 2;
        } catch (...) {
            b.exclusion_shape_id = 0;
        }
    }
}

// --- transporters.json -----------------------------------------------------

struct TransporterSpeed {
    int none = 0;
    int road = 0;
    int trai = 0;
    int rail = 0;
    int cana = 0;
    int deep = 0;
    int dese = 0;
};

inline void from_json(const nlohmann::json& j, TransporterSpeed& s) {
    s.none = j.value("none", 0);
    s.road = j.value("road", 0);
    s.trai = j.value("trai", 0);
    s.rail = j.value("rail", 0);
    s.cana = j.value("cana", 0);
    s.deep = j.value("deep", 0);
    s.dese = j.value("dese", 0);
}

struct TransporterEpisodeStats {
    int capacity = 0;
    int cost = 0;
    std::string path_type;
    std::string tech;
    std::string site;  // the kind of depot a market needs for it, or "none"
    TransporterSpeed speed;
};

inline void from_json(const nlohmann::json& j, TransporterEpisodeStats& s) {
    s.capacity = j.value("capacity", 0);
    s.cost = j.value("cost", 0);
    s.path_type = j.value("path_type", "");
    s.tech = j.value("tech", "");
    s.site = j.value("site", "none");
    j.at("speed").get_to(s.speed);
}

/// A wagon a transporter pulls.
struct Wagon {
    std::string row;  // sprite row, e.g. "row1"
    int spacing = 0;
};

inline void from_json(const nlohmann::json& j, Wagon& w) {
    j.at("row").get_to(w.row);
    j.at("spacing").get_to(w.spacing);
}

struct Transporter {
    std::string name;
    std::string depot_class;
    bool is_boat = false;
    bool drawn_by_animals = false;
    std::vector<Wagon> wagons;
    std::map<std::string, TransporterEpisodeStats> by_episode;

    /// Its figures in an episode; null if it is not in it.
    const TransporterEpisodeStats* in_episode(const std::string& episode) const {
        const auto it = by_episode.find(episode);
        return it != by_episode.end() ? &it->second : nullptr;
    }
};

/// One sprite row of a transporter in units.json.
struct UnitRow {
    int frames = 0;  // length of the walk cycle
    // Where smoke starts, per direction, from the placement point; may be empty.
    std::vector<std::array<int, 2>> smoke;
};

inline void from_json(const nlohmann::json& j, UnitRow& r) {
    j.at("frames").get_to(r.frames);
    r.smoke = j.value("smoke", std::vector<std::array<int, 2>>{});
}

inline void from_json(const nlohmann::json& j, Transporter& t) {
    j.at("name").get_to(t.name);
    t.depot_class = j.value("depot_class", "");
    t.is_boat = j.value("is_boat", false);
    t.drawn_by_animals = j.value("anim", false);
    t.wagons = j.value("wagons", std::vector<Wagon>{});
    t.by_episode.clear();
    for (const auto& [episode, stats] : j.at("by_episode").items()) {
        t.by_episode.emplace(episode, stats.get<TransporterEpisodeStats>());
    }
}

// --- bandits.json / guards.json --------------------------------------------

struct CombatStats {
    std::string name;
    std::string desc;
    int attack = 0;
    int defense = 0;
    int force = 0;
    int range = 0;
    int speed = 0;
    bool amphibious = false;
};

inline void from_json(const nlohmann::json& j, CombatStats& c) {
    c.name = j.value("name", "");
    c.desc = j.value("desc", "");
    c.attack = j.value("atta", 0);
    c.defense = j.value("defe", 0);
    c.force = j.value("forc", 0);
    c.range = j.value("rang", 0);
    c.speed = j.value("spee", 0);
    c.amphibious = j.value("amphibious", false);
}

using Bandit = CombatStats;

struct Guard {
    CombatStats combat;
    int cost = 0;
    std::string produced_by_building;
    std::vector<std::string> required_weapon;
};

inline void from_json(const nlohmann::json& j, Guard& g) {
    j.get_to(g.combat);
    g.cost = j.value("cost", 0);
    g.produced_by_building = json_string_or(j, "produced_by_building", "");
    g.required_weapon = json_to_string_list(j.at("required_weapon"));
}

// --- abilities.json (array, indexed 0-12) -----------------------------------

struct Ability {
    int id = 0;
    std::string name;
    std::string desc;
    int bonus = 0;
    int rank = 0;
};

inline void from_json(const nlohmann::json& j, Ability& a) {
    a.id = j.value("id", 0);
    a.name = j.value("name", "");
    a.desc = j.value("desc", "");
    a.bonus = j.value("bonus", 0);
    a.rank = j.value("rank", 0);
}

// --- technologies.json -------------------------------------------------------

struct TechnologyUnlocks {
    std::vector<std::string> buildings;
    std::vector<std::string> transporters;
    std::vector<std::string> pathways;
};

inline void from_json(const nlohmann::json& j, TechnologyUnlocks& u) {
    u.buildings = json_to_string_list_any(j.value("buildings", nlohmann::json::array()));
    u.transporters = json_to_string_list_any(j.value("transporters", nlohmann::json::array()));
    u.pathways = json_to_string_list_any(j.value("pathways", nlohmann::json::array()));
}

struct Technology {
    std::string name;
    std::string flavor_text;
    std::string episode;
    int cost = 0;
    int available_at_tick = 0;
    std::vector<std::string> prerequisites;  // technology ids
    TechnologyUnlocks unlocks;
    int exclusive_ticks = 0;  // how long its first buyer has it alone
};

inline void from_json(const nlohmann::json& j, Technology& t) {
    t.name = j.value("name", "");
    t.flavor_text = j.value("flavor_text", "");
    t.episode = j.value("episode", "");
    t.cost = j.value("cost", 0);
    t.available_at_tick = j.value("available_at_tick", 0);
    t.prerequisites = j.value("prerequisites", std::vector<std::string>{});
    j.at("unlocks").get_to(t.unlocks);
    if (const auto extra = j.find("extra"); extra != j.end()) {
        const auto excl = extra->find("excl");
        if (excl != extra->end() && excl->is_number()) t.exclusive_ticks = excl->get<int>();
    }
}

// --- episodes.json -------------------------------------------------------------

struct EpisodeRegion {
    std::string id;
    std::string name;
    std::string file;
    std::string music;
    int x = 0;
    int y = 0;
    // How many buildings of each of the map's site groups stand, by group.
    std::vector<int> quotas;
};

inline void from_json(const nlohmann::json& j, EpisodeRegion& r) {
    r.id = j.value("id", "");
    r.name = j.value("name", "");
    r.file = j.value("file", "");
    r.music = j.value("music", "");
    r.x = j.value("x", 0);
    r.y = j.value("y", 0);
    r.quotas = j.value("quotas", std::vector<int>{});
}

struct Merchant {
    std::string name;
    int hire_cost = 0;
    int ability = 0;
};

inline void from_json(const nlohmann::json& j, Merchant& m) {
    m.name = json_string_or(j, "name", "");
    m.hire_cost = j.value("hire_cost", 0);
    m.ability = j.value("ability", 0);
}

/// A signpost at a map edge; `mate` is the one it leads to, on another region.
struct Signpost {
    std::string name;
    std::string mate;
    int distance = 0;  // ticks the crossing takes
    int peril = 0;     // how likely a bandit encounter on the way is
    int force = 0;     // how strong the bandits are
};

inline void from_json(const nlohmann::json& j, Signpost& s) {
    s.name = j.value("name", "");
    s.mate = j.value("mate", "");
    s.distance = j.value("distance", 0);
    s.peril = j.value("peril", 0);
    s.force = j.value("force", 0);
}

/// An entry of the High Scores table the game comes with.
struct ShippedScore {
    int score = 0;
    std::string name;
    int family = 0;  // the family's 1-based `play` record
};

inline void from_json(const nlohmann::json& j, ShippedScore& s) {
    j.at("score").get_to(s.score);
    j.at("name").get_to(s.name);
    j.at("family").get_to(s.family);
}

/// The goods whose sale in certain regions scores points.
struct LuxurySales {
    std::string made_in;  // a region the good must be made or sold in; empty for any
    // The goods that count, by the market's region; under "" wherever it is.
    std::map<std::string, std::vector<std::string>> markets;
};

inline void from_json(const nlohmann::json& j, LuxurySales& l) {
    l.made_in = j.at("made_in").is_string() ? j.at("made_in").get<std::string>() : "";
    j.at("markets").get_to(l.markets);
}

/// One family of an episode (`epis.<ep>.play.<n>`).
struct EpisodePlayer {
    std::string family;
    std::string region;  // start region id
    int x = 0;           // of its name on the New Game map
    int y = 0;
    int money = 0;
};

inline void from_json(const nlohmann::json& j, EpisodePlayer& p) {
    p.family = json_string_or(j, "family", "");
    p.region = json_string_or(j, "region", "");
    p.x = j.value("x", 0);
    p.y = j.value("y", 0);
    p.money = j.value("money", 0);
}

/// The price per tile of laying one path type, by what is already on the tile.
struct PathPrices {
    int none = 0;
    int trai = 0;
    int road = 0;
    int rail = 0;
    int cana = 0;
    int wate = 0;
};

inline void from_json(const nlohmann::json& j, PathPrices& p) {
    p.none = j.value("none", 0);
    p.trai = j.value("trai", 0);
    p.road = j.value("road", 0);
    p.rail = j.value("rail", 0);
    p.cana = j.value("cana", 0);
    p.wate = j.value("wate", 0);
}

struct RecipeInput {
    std::string commodity;
    int amount = 0;
};

inline void from_json(const nlohmann::json& j, RecipeInput& r) {
    r.commodity = j.value("commodity", "");
    r.amount = j.value("amount", 0);
}

/// How one commodity is made and superseded in one episode.
struct EpisodeCommodity {
    std::vector<RecipeInput> inputs;
    int rate = 0;                      // ticks to make one unit at base price
    std::string produced_by_building;  // building id without the culture
    std::string research_required;     // technology id without the episode
    std::string replaces;              // the older good this one replaces
    std::string removed_by;            // the good whose arrival removes this one
    std::string inferior_to;           // once this is available, demand is not shown
};

inline void from_json(const nlohmann::json& j, EpisodeCommodity& c) {
    c.inputs = j.value("inputs", std::vector<RecipeInput>{});
    const auto rate = j.find("rate");
    c.rate = rate != j.end() && rate->is_number() ? rate->get<int>() : 0;
    c.produced_by_building = json_string_or(j, "produced_by_building", "");
    c.research_required = json_string_or(j, "research_required", "");
    if (const auto it = j.find("obsolescence"); it != j.end()) {
        c.replaces = json_string_or(*it, "replaces", "");
        c.removed_by = json_string_or(*it, "removed_by", "");
        c.inferior_to = json_string_or(*it, "inferior_to", "");
    }
}

/// What a building asks for of one commodity.
struct Demand {
    int coins = 0;     // added each time
    int interval = 1;  // ticks between additions at base price
};

inline void from_json(const nlohmann::json& j, Demand& d) {
    d.coins = j.value("coins", 0);
    d.interval = j.value("interval", 1);
}

/// An event an episode has set for a year.
struct HistoricalEvent {
    std::string id;
    std::string name;
    int year = 0;        // negative is BC
    std::string type;    // key into the events table
    std::string target;  // a region or signpost id
    double min_years = 0;
    double max_years = 0;
};

inline void from_json(const nlohmann::json& j, HistoricalEvent& e) {
    e.id = json_string_or(j, "id", "");
    e.name = json_string_or(j, "name", "");
    e.year = j.value("year", 0);
    e.type = json_string_or(j, "type", "");
    e.target = json_string_or(j, "target", "");
    e.min_years = j.value("min_length", 0.0);
    e.max_years = j.value("max_length", 0.0);
}

struct Episode {
    std::string name;
    std::string desc;
    std::vector<HistoricalEvent> historical_events;
    std::vector<std::string> random_events;  // the types that can happen
    std::vector<std::string> bandits;        // ids into the bandits table
    std::vector<EpisodeRegion> regions;
    std::vector<Merchant> merchants;
    std::vector<int> abilities;           // that a merchant can gain here
    std::vector<int> ability_thresholds;  // lifetime earnings for the 2nd, 3rd, 4th
    std::vector<std::string> technologies;
    std::string map_art;  // Episode Map art, `a_ui/wmap/<map_art>`
    int rank = 0;         // Merchant Prince rank value
    std::map<std::string, Signpost> signs;  // by signpost id

    std::vector<EpisodePlayer> players;
    int start_year = 0;  // negative is BC
    int end_year = 0;    // played in full
    int ticks_per_year = 0;
    int list_order = -1;  // New Game list position; -1 if not listed
    bool no_ai = false;   // no opponent families
    // What the special victory points and wealth are multiplied by.
    double victory_weight = 1.0;
    double wealth_weight = 1.0;
    LuxurySales luxury_sales;  // empty in the episodes that score none
    int late_tick = 0;  // from this tick `late_trade_ratio` replaces `trade_ratio`
    double trade_ratio = 0.0;
    double late_trade_ratio = 0.0;
    std::map<std::string, PathPrices> path_prices;  // by path type: trai, road, rail, cana

    std::map<std::string, EpisodeCommodity> commodities;
    // By building id without the culture, then commodity.
    std::map<std::string, std::map<std::string, Demand>> demand;
    std::vector<std::string> guards;  // the guard ids on offer, in order
    // The population check adds houses above one, removes them below the other.
    float growth_threshold = 0;
    float decline_threshold = 0;
};

inline void from_json(const nlohmann::json& j, Episode& e) {
    e.name = j.value("name", "");
    e.desc = j.value("desc", "");
    e.map_art = json_string_or(j, "map_art", "");
    e.rank = j.value("rank", 0);
    e.signs = j.value("signs", std::map<std::string, Signpost>{});
    j.at("regions").get_to(e.regions);
    j.at("merchants").get_to(e.merchants);
    j.at("technologies").get_to(e.technologies);
    e.commodities = j.value("commodities", std::map<std::string, EpisodeCommodity>{});
    e.demand = j.value("demand", std::map<std::string, std::map<std::string, Demand>>{});
    j.at("guards").get_to(e.guards);
    e.historical_events = j.value("historical_events", std::vector<HistoricalEvent>{});
    e.abilities = j.value("abilities", std::vector<int>{});
    e.ability_thresholds = j.value("ability_thresholds", std::vector<int>{});
    e.random_events = j.value("random_events", std::vector<std::string>{});
    e.bandits = j.value("bandits", std::vector<std::string>{});
    e.path_prices = j.value("path_prices", std::map<std::string, PathPrices>{});
    e.players = j.value("players", std::vector<EpisodePlayer>{});
    // A field can be null. The type of `fallback` is the type read.
    const auto number = [&j]<typename T>(const char* key, T fallback) {
        const auto found = j.find(key);
        return found != j.end() && found->is_number() ? found->get<T>() : fallback;
    };
    e.start_year = number("start_year", 0);
    e.end_year = number("end_year", 0);
    e.ticks_per_year = number("ticks_per_year", 0);
    e.list_order = number("list_order", -1);
    e.no_ai = j.value("no_ai", false);
    e.victory_weight = number("victory_weight", 1.0);
    e.wealth_weight = number("wealth_weight", 1.0);
    const auto luxury = j.find("luxury_sales");
    if (luxury != j.end() && luxury->is_object()) e.luxury_sales = luxury->get<LuxurySales>();
    e.late_tick = number("late_tick", 0);
    e.trade_ratio = number("trade_ratio", 0.0);
    e.late_trade_ratio = number("late_trade_ratio", 0.0);
    e.growth_threshold = number("growth_threshold", 0.0f);
    e.decline_threshold = number("decline_threshold", 0.0f);
}

// --- events.json -----------------------------------------------------------------

/// A kind of event: war, famine and so on.
struct EventType {
    std::string name;
    std::string scope;  // what it happens to: "regi", "mark" or "sign"
    double min_years = 0;
    double max_years = 0;
    double spec = 0;  // what it means depends on the type
    // What the coins buildings add for goods of a category are multiplied by;
    // 0 leaves them alone.
    double food = 0;
    double luxury = 0;
    double medicine = 0;
    double military = 0;
};

inline void from_json(const nlohmann::json& j, EventType& e) {
    e.name = json_string_or(j, "name", "");
    const nlohmann::json p = j.value("params", nlohmann::json::object());
    e.scope = json_string_or(p, "scop", "");
    e.min_years = p.value("mind", 0.0);
    e.max_years = p.value("maxd", 0.0);
    e.spec = p.value("spec", 0.0);
    e.food = p.value("food", 0.0);
    e.luxury = p.value("luxd", 0.0);
    e.medicine = p.value("medd", 0.0);
    e.military = p.value("mild", 0.0);
}

// --- config.json ---------------------------------------------------------------

/// The economy constants (spec/simulation.md "Economy constants").
struct EconomyConfig {
    // Price steps while nothing is on offer, and falls per unit on offer.
    float price_step_away_from_base = 0;
    float price_step_toward_base = 0;
    float price_fall_away_from_base = 0;
    float price_fall_toward_base = 0;
    int price_history = 0;
    float resource_profit_margin = 0;
    int population_interval = 0;
    float surplus_weight = 0;      // per unit on offer, in the population check
    float surplus_weight_max = 0;
    float house_centre_pull = 0;   // how far a new house is drawn to the centre
    // The least demand, in coins a tick, shown as each level from 1 up.
    std::vector<float> demand_levels;
    int merchant_impatience_ticks = 0;
    // Game play tips: how often a merchant with no route is pointed out, and
    // the ticks after which the advice on pausing and on the victory conditions
    // is given.
    int no_route_reminder_ticks = 0;
    int pause_tip_tick = 0;
    int victory_tip_tick = 0;
    // The share of a transporter's cost lost when it is traded in.
    float transporter_depreciation = 0;
    // Ticks without new demand after which a good's running total is dropped.
    int demand_reset_ticks = 0;
    // The percent chance of a random event in a year: what it starts at, how
    // much each quiet year adds and the most it reaches.
    int event_chance = 0;
    int event_chance_step = 0;
    int event_chance_max = 0;
    // Bandits: what a bribe adds to the cargo's base price, the share of loot
    // that does not strengthen them, the loot that makes one point of force and
    // the ticks between the steps by which a signpost's force recovers.
    float parley_factor = 0;
    float bandit_loot_kept = 0;
    float bandit_force_value = 0;
    int bandit_recovery_ticks = 0;
};

inline void from_json(const nlohmann::json& j, EconomyConfig& c) {
    j.at("merchant_impatience_ticks").get_to(c.merchant_impatience_ticks);
    j.at("no_route_reminder_ticks").get_to(c.no_route_reminder_ticks);
    j.at("pause_tip_tick").get_to(c.pause_tip_tick);
    j.at("victory_tip_tick").get_to(c.victory_tip_tick);
    j.at("transporter_depreciation").get_to(c.transporter_depreciation);
    j.at("price_step_away_from_base").get_to(c.price_step_away_from_base);
    j.at("price_step_toward_base").get_to(c.price_step_toward_base);
    j.at("price_fall_away_from_base").get_to(c.price_fall_away_from_base);
    j.at("price_fall_toward_base").get_to(c.price_fall_toward_base);
    j.at("price_history").get_to(c.price_history);
    j.at("resource_profit_margin").get_to(c.resource_profit_margin);
    j.at("population_interval").get_to(c.population_interval);
    j.at("surplus_weight").get_to(c.surplus_weight);
    j.at("surplus_weight_max").get_to(c.surplus_weight_max);
    j.at("house_centre_pull").get_to(c.house_centre_pull);
    j.at("demand_levels").get_to(c.demand_levels);
    j.at("demand_reset_ticks").get_to(c.demand_reset_ticks);
    j.at("event_chance").get_to(c.event_chance);
    j.at("event_chance_step").get_to(c.event_chance_step);
    j.at("event_chance_max").get_to(c.event_chance_max);
    j.at("parley_factor").get_to(c.parley_factor);
    j.at("bandit_loot_kept").get_to(c.bandit_loot_kept);
    j.at("bandit_force_value").get_to(c.bandit_force_value);
    j.at("bandit_recovery_ticks").get_to(c.bandit_recovery_ticks);
}

}  // namespace opente::data
