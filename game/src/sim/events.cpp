#include "sim/events.h"

#include <algorithm>
#include <utility>

#include "data/building_id.h"
#include "sim/economy.h"
#include "sim/trading.h"

namespace opente::sim {

namespace {

/// A random place in a list that is not empty.
template <class T>
std::size_t any_of_list(const std::vector<T>& list, Random& random) {
    return static_cast<std::size_t>(random() % list.size());
}

/// Takes one entry out of the list at random.
template <class T>
T draw(std::vector<T>& list, Random& random) {
    const auto at = list.begin() + static_cast<std::ptrdiff_t>(any_of_list(list, random));
    T drawn = std::move(*at);
    list.erase(at);
    return drawn;
}

bool in_category(const data::Commodity& good, const std::string& category) {
    if (category == "food") return good.food;
    if (category == "luxu") return good.luxury;
    if (category == "medi") return good.medicine;
    return good.military;
}

int scaled(int value, double factor) {
    return static_cast<int>(static_cast<float>(value) * static_cast<float>(factor));
}

int workshops_in(const data::DataRegistry& registry, const Market& market) {
    return static_cast<int>(
        std::count_if(market.members.begin(), market.members.end(), [&](const Member& m) {
            return registry.building(m.id).type == "bpro";
        }));
}

/// The types whose effect is on what buildings pay for goods.
bool changes_demand(const data::EventType& type, const std::string& id) {
    return id == "warr" || id == "shor" || type.food != 0 || type.luxury != 0 ||
           type.medicine != 0 || type.military != 0;
}

bool has_land_bandits(const data::DataRegistry& registry, const data::Episode& episode) {
    return std::any_of(
        episode.bandits.begin(), episode.bandits.end(),
        [&](const std::string& id) { return !registry.bandit(id).amphibious; });
}

}  // namespace

Events::Events(const data::DataRegistry& registry, const std::string& episode_id,
               bool random_events, bool historical_events)
    : registry_(&registry),
      episode_(&registry.episode(episode_id)),
      chance_(registry.economy().event_chance),
      random_on_(random_events),
      historical_on_(historical_events) {}

// --- The calendar ----------------------------------------------------------------

void Events::new_year(EventContext& context, int year) {
    const data::EconomyConfig& config = registry_->economy();
    bool started = false;
    for (const data::HistoricalEvent& record : episode_->historical_events) {
        if (!historical_on_ || record.year != year) continue;
        if (!possible(context, registry_->event(record.type))) continue;
        if (const std::optional<Aim> aim = aim_historical(context, record)) {
            start(context, record.type, *aim, &record);
            chance_ = config.event_chance;
            started = true;
        }
    }

    if (!started && random_on_ && !episode_->random_events.empty() &&
        static_cast<int>(context.random() % 100) < chance_) {
        std::vector<std::string> candidates = episode_->random_events;
        std::erase(candidates, last_type_);
        while (!candidates.empty()) {
            const std::string type = draw(candidates, context.random);
            if (force(context, type)) break;
        }
        chance_ = config.event_chance;
        return;
    }
    // A year with a historical event also counts towards the next random one.
    chance_ = std::min(chance_ + config.event_chance_step, config.event_chance_max);
}

void Events::tick() {
    for (auto it = active_.begin(); it != active_.end();) {
        if (--it->ticks_left > 0) {
            ++it;
            continue;
        }
        notices_.push_back({false, std::move(*it)});
        it = active_.erase(it);
    }
}

bool Events::force(EventContext& context, const std::string& type) {
    if (!possible(context, registry_->event(type))) return false;
    const std::optional<Aim> aim = aim_at_random(context, type);
    if (!aim) return false;
    start(context, type, *aim, nullptr);
    return true;
}

std::vector<EventNotice> Events::take_notices() { return std::exchange(notices_, {}); }

void Events::start(EventContext& context, const std::string& type, const Aim& aim,
                   const data::HistoricalEvent* record) {
    const data::EventType& kind = registry_->event(type);
    ActiveEvent event;
    event.serial = ++serial_;
    event.type = type;
    event.region = aim.region;
    event.market = aim.market;
    event.signpost = aim.signpost;
    event.good = aim.good;

    const double least = record ? record->min_years : kind.min_years;
    const double most = record ? record->max_years : kind.max_years;
    if (record) event.record = record->id;
    const double roll = static_cast<double>(context.random() % 10000 + 1) / 10000.0;
    event.ticks_left =
        static_cast<int>((least + roll * (most - least)) * context.ticks_per_year);

    const world::World& world = context.world;
    if (aim.market) {
        event.names[0] = market_name(world, *registry_, context.economy, *aim.market);
    } else if (aim.region >= 0) {
        event.names[0] = world.region(aim.region).name();
        if (type == "binv") event.names[1] = event.names[0];
        if (!aim.good.empty()) event.names[1] = registry_->commodity(aim.good).name;
    } else {
        const data::Signpost& sign = episode_->signs.at(aim.signpost);
        event.names[0] = sign.name;
        if (const auto here = world.find_signpost(aim.signpost))
            event.names[1] = world.region(here->region).name();
        if (const auto there = world.find_signpost(sign.mate))
            event.names[2] = world.region(there->region).name();
    }

    last_type_ = type;
    active_.push_back(event);
    notices_.push_back({true, std::move(event)});

    // What happens once, as it starts.
    if (type == "cwar") {
        context.economy.civil_war(context.world, aim.region, static_cast<float>(kind.spec),
                                  context.random);
    } else if (type == "shor") {
        context.economy.destroy_unowned_offers(aim.region, aim.good);
    }
}

// --- Where an event can happen ----------------------------------------------------

bool Events::good_available(const EventContext& context, const std::string& category) const {
    for (const auto& [id, entry] : episode_->commodities) {
        const data::Commodity& good = registry_->commodity(id);
        if (in_category(good, category) && context.economy.available(id, context.technologies))
            return true;
    }
    return false;
}

bool Events::possible(const EventContext& context, const data::EventType& type) const {
    return (type.food == 0 || good_available(context, "food")) &&
           (type.luxury == 0 || good_available(context, "luxu")) &&
           (type.medicine == 0 || good_available(context, "medi")) &&
           (type.military == 0 || good_available(context, "mili"));
}

bool Events::pick_shortage(EventContext& context, int region, Aim& aim) const {
    // The kinds of building this region has in a market.
    std::set<std::string> here;
    for (const Market& market : context.economy.markets())
        if (market.region == region)
            for (const Member& member : market.members)
                here.insert(data::building_tag(member.id));

    // A made good that one of them asks for.
    std::vector<std::string> goods;
    for (const auto& [id, entry] : episode_->commodities) {
        if (entry.inputs.empty() || !context.economy.available(id, context.technologies))
            continue;
        const bool asked =
            std::any_of(here.begin(), here.end(), [&](const std::string& tag) {
                const auto wanted = episode_->demand.find(tag);
                return wanted != episode_->demand.end() && wanted->second.count(id) != 0;
            });
        if (asked) goods.push_back(id);
    }
    if (goods.empty()) return false;
    aim.good = goods[any_of_list(goods, context.random)];
    return true;
}

bool Events::region_qualifies(EventContext& context, const std::string& type, int region,
                              Aim& aim) const {
    const auto has_in_market = [&](const auto& wanted) {
        const std::vector<world::PlacedBuilding>& standing =
            context.world.region(region).buildings();
        return std::any_of(standing.begin(), standing.end(),
                           [&](const world::PlacedBuilding& b) {
                               return context.economy.member_at(region, b.x, b.y) &&
                                      wanted(registry_->building(b.id));
                           });
    };
    if (type == "blig" || type == "quak") {
        const char* category = type == "blig" ? "farm" : "mine";
        return has_in_market([&](const data::Building& b) {
            return b.type == "bres" && b.category == category;
        });
    }
    if (type == "typh")
        return has_in_market(
            [](const data::Building& b) { return b.type == "bres" && b.aqua; });
    if (type == "icon")
        return has_in_market([](const data::Building& b) { return b.religion; });
    if (type == "fami") return good_available(context, "food");
    if (type == "binv")
        return context.combat && context.world.region_count() > 1 &&
               has_land_bandits(*registry_, *episode_);
    if (type == "shor") return pick_shortage(context, region, aim);
    return true;
}

std::optional<Events::Aim> Events::aim_at_market(EventContext& context, const std::string& type,
                                                 int region) const {
    // `region` -1 is anywhere; otherwise the event is bound for that region and
    // settles for its best market if none is big enough.
    std::vector<const Market*> markets;
    for (const Market& market : context.economy.markets())
        if (region < 0 || market.region == region) markets.push_back(&market);

    const double threshold = registry_->event(type).spec;
    const Market* best = nullptr;
    int best_size = 0;
    while (!markets.empty()) {
        const Market* market = draw(markets, context.random);
        const int size = type == "amba"   ? market->dwellings
                         : type == "stri" ? workshops_in(*registry_, *market)
                                          : 0;
        if ((type != "amba" && type != "stri") || size >= threshold) {
            best = market;
            break;
        }
        if (region >= 0 && size > best_size) {
            best = market;
            best_size = size;
        }
    }
    if (!best) return std::nullopt;
    Aim aim;
    aim.market = MarketRef{best->region, best->x, best->y};
    return aim;
}

std::optional<Events::Aim> Events::aim_at_random(EventContext& context,
                                                 const std::string& type) const {
    const std::string& scope = registry_->event(type).scope;
    if (scope == "mark") return aim_at_market(context, type, -1);
    if (scope == "regi") {
        std::vector<int> regions;
        for (int i = 0; i < context.world.region_count(); ++i) regions.push_back(i);
        while (!regions.empty()) {
            Aim aim;
            aim.region = draw(regions, context.random);
            if (region_qualifies(context, type, aim.region, aim)) return aim;
        }
        return std::nullopt;
    }

    if (!context.combat || context.world.region_count() <= 1 ||
        !has_land_bandits(*registry_, *episode_))
        return std::nullopt;
    std::vector<std::string> signs;
    for (const auto& [id, sign] : episode_->signs) signs.push_back(id);
    while (!signs.empty()) {
        Aim aim;
        aim.signpost = draw(signs, context.random);
        const data::Signpost& sign = episode_->signs.at(aim.signpost);
        // How strong the bandits there are now, after what else is going on.
        int force = sign.force;
        for (const ActiveEvent& other : active_)
            if (other.signpost == aim.signpost)
                force = std::max(0, scaled(force, registry_->event(other.type).spec));
        if (force >= 1 && sign.peril != 0 && context.world.find_signpost(aim.signpost))
            return aim;
    }
    return std::nullopt;
}

std::optional<Events::Aim> Events::aim_historical(EventContext& context,
                                                  const data::HistoricalEvent& event) const {
    const std::string& scope = registry_->event(event.type).scope;
    Aim aim;
    if (scope == "sign") {
        if (!episode_->signs.count(event.target)) return std::nullopt;
        aim.signpost = event.target;
        return aim;
    }
    for (int i = 0; i < context.world.region_count(); ++i) {
        // The world's regions are the episode's, in order.
        if (episode_->regions[static_cast<std::size_t>(i)].id != event.target) continue;
        if (scope == "mark") return aim_at_market(context, event.type, i);
        aim.region = i;
        return aim;
    }
    return std::nullopt;
}

// --- What the running events change -------------------------------------------------

bool Events::affects(const ActiveEvent& event, const Market& market) const {
    if (event.market)
        return *event.market == MarketRef{market.region, market.x, market.y};
    return event.region == market.region;
}

double Events::multiplier(const ActiveEvent& event, const std::string& id) const {
    const data::EventType& type = registry_->event(event.type);
    const data::Commodity& good = registry_->commodity(id);
    if (event.type == "warr") return type.spec;
    if (event.type == "shor") return event.good == id ? type.spec : 0.0;
    // One multiplier at most: the first category the good and the event share.
    if (good.food && type.food != 0) return type.food;
    if (good.luxury && type.luxury != 0) return type.luxury;
    if (good.medicine && type.medicine != 0) return type.medicine;
    if (good.military && type.military != 0) return type.military;
    return 0.0;
}

int Events::demand_coins(const Market& market, const std::string& good, int coins) const {
    for (const ActiveEvent& event : active_) {
        if (!affects(event, market) ||
            !changes_demand(registry_->event(event.type), event.type))
            continue;
        if (const double factor = multiplier(event, good); factor != 0)
            coins = scaled(coins, factor);
        coins = std::max(coins, 1);
    }
    return coins;
}

bool Events::temples_idle(const Market& market) const {
    return std::any_of(active_.begin(), active_.end(), [&](const ActiveEvent& e) {
        return e.type == "icon" && affects(e, market);
    });
}

bool Events::halted(const Market& market, const data::Building& building) const {
    if (building.type != "bres") return false;
    return std::any_of(active_.begin(), active_.end(), [&](const ActiveEvent& e) {
        const bool stops = (e.type == "blig" && building.category == "farm") ||
                           (e.type == "quak" && building.category == "mine") ||
                           (e.type == "typh" && building.aqua);
        return stops && affects(e, market);
    });
}

bool Events::struck(const Market& market) const {
    return std::any_of(active_.begin(), active_.end(), [&](const ActiveEvent& e) {
        return e.type == "stri" && affects(e, market);
    });
}

int Events::resource_time(const Market& market, const data::Building& building,
                          const std::string& good, int ticks) const {
    // Famine slows food from the land, not from the water.
    if (building.aqua || !registry_->commodity(good).food) return ticks;
    for (const ActiveEvent& event : active_)
        if (event.type == "fami" && affects(event, market))
            ticks = scaled(ticks, registry_->event(event.type).spec);
    return ticks;
}

// --- What to show ----------------------------------------------------------------------

std::vector<const ActiveEvent*> Events::on_market(const Market& market) const {
    std::vector<const ActiveEvent*> found;
    for (const ActiveEvent& event : active_)
        if (affects(event, market)) found.push_back(&event);
    return found;
}

std::vector<const ActiveEvent*> Events::on_building(const Market& market,
                                                    const Member& member) const {
    const data::Building& building = registry_->building(member.id);
    const auto wanted = episode_->demand.find(data::building_tag(member.id));
    std::vector<const ActiveEvent*> found;
    for (const ActiveEvent& event : active_) {
        if (!affects(event, market)) continue;
        const data::EventType& type = registry_->event(event.type);
        bool touches = false;
        if (wanted != episode_->demand.end()) {
            touches = event.type == "icon" && building.religion;
            if (changes_demand(type, event.type))
                for (const auto& [id, demand] : wanted->second)
                    touches |= market.goods.count(id) != 0 && multiplier(event, id) != 0;
        } else if (building.type == "bres") {
            touches = (event.type == "blig" && building.category == "farm") ||
                      (event.type == "quak" && building.category == "mine") ||
                      (event.type == "typh" && building.aqua);
            if (event.type == "fami" && !building.aqua)
                for (const Line& line : member.lines)
                    touches |= registry_->commodity(line.commodity).food;
        } else if (building.type == "bpro") {
            touches = event.type == "stri";
        }
        if (touches) found.push_back(&event);
    }
    return found;
}

// Both are worked out afresh from the episode and what is running, so a signpost
// is as it was again once its events are over.

int Events::bandit_force(int region, const std::string& signpost) const {
    int force = episode_->signs.at(signpost).force;
    for (const ActiveEvent* event : on_signpost(region, signpost))
        if (event->type == "patr" || event->type == "raid")
            force = std::max(0, scaled(force, registry_->event(event->type).spec));
    return force;
}

int Events::bandit_presence(int region, const std::string& signpost) const {
    const data::Signpost& sign = episode_->signs.at(signpost);
    int presence = sign.force >= 1 ? sign.peril : 0;
    for (const ActiveEvent* event : on_signpost(region, signpost))
        if (event->type == "patr" || event->type == "raid" || event->type == "binv")
            presence = std::max(0, scaled(presence, registry_->event(event->type).spec));
    return presence;
}

std::vector<const ActiveEvent*> Events::on_signpost(int region,
                                                    const std::string& signpost) const {
    std::vector<const ActiveEvent*> found;
    for (const ActiveEvent& event : active_)
        if (event.signpost == signpost || (event.type == "binv" && event.region == region))
            found.push_back(&event);
    return found;
}

}  // namespace opente::sim
