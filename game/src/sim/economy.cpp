#include "sim/economy.h"

#include <algorithm>
#include <optional>

#include "data/building_id.h"
#include "sim/construction.h"
#include "sim/events.h"
#include "world/placement.h"

namespace opente::sim {

namespace {

/// The market whose radius holds the first tile of `building` that is in any,
/// going down each column in turn. Null if none does.
Market* market_for(std::vector<Market>& markets, const world::Region& region, int region_index,
                   const world::PlacedBuilding& building) {
    for (int x = building.x; x < building.x + building.width; ++x) {
        for (int y = building.y; y < building.y + building.height; ++y) {
            for (Market& market : markets) {
                if (market.region != region_index) continue;
                const world::PlacedBuilding* hub = region.building_with_corner(market.x, market.y);
                if (hub && world::in_radius(*hub, {x, y})) return &market;
            }
        }
    }
    return nullptr;
}

/// The whole number in `amount`, and one more with the chance of what is left.
int rounded_by_chance(float amount, Random& random) {
    const int whole = static_cast<int>(amount);
    const float rest = amount - static_cast<float>(whole);
    return whole + (random.fraction() < rest ? 1 : 0);
}

/// The line that makes `commodity` no longer waits for its inputs.
void stop_waiting(Member& member, const std::string& commodity) {
    for (auto& [input, queue] : member.waiting) std::erase(queue, commodity);
}

}  // namespace

Economy::Economy(const data::DataRegistry& registry, const std::string& episode_id)
    : registry_(&registry),
      episode_(&registry.episode(episode_id)),
      episode_id_(episode_id) {}

Member Economy::new_member(const world::PlacedBuilding& building) {
    Member member;
    member.number = ++last_number_;
    member.x = building.x;
    member.y = building.y;
    member.id = building.id;
    member.owner = building.owner;
    return member;
}

Member Economy::join(const Key& key, const world::PlacedBuilding& building) {
    Member member = new_member(building);
    const auto kept = idle_.find(key);
    if (kept != idle_.end()) {
        member.lines = std::move(kept->second.lines);
        member.cash = kept->second.cash;
        idle_.erase(kept);
    }
    return member;
}

Member Economy::workings(int region, const world::PlacedBuilding& building,
                         const std::set<std::string>& technologies) const {
    Member member;
    if (const Member* found = member_at(region, building.x, building.y)) {
        member = *found;
    } else {
        const auto kept = idle_.find({region, building.x, building.y, building.id});
        if (kept != idle_.end()) {
            member = kept->second;
        } else {
            member.x = building.x;
            member.y = building.y;
            member.id = building.id;
            member.owner = building.owner;
        }
    }
    add_lines(member, technologies);
    return member;
}

bool Economy::set_line(int region, const world::PlacedBuilding& building,
                       const std::set<std::string>& technologies,
                       const std::string& commodity, LineMode mode) {
    Member* member = nullptr;
    for (Market& market : markets_) {
        if (market.region != region) continue;
        for (Member& m : market.members)
            if (m.x == building.x && m.y == building.y) member = &m;
    }
    if (!member) {
        if (mode == LineMode::Active) return false;
        const Key key{region, building.x, building.y, building.id};
        member = &idle_.try_emplace(key, workings(region, building, technologies))
                      .first->second;
    }
    add_lines(*member, technologies);
    for (Line& line : member->lines) {
        if (line.commodity != commodity) continue;
        line.automatic = mode == LineMode::Auto;
        if (mode == LineMode::Auto) break;  // the next tick decides whether it works
        line.on = mode == LineMode::Active;
        if (line.on) break;
        // It stops asking for what it still needs, and keeps what it has.
        stop_waiting(*member, commodity);
    }
    return true;
}

void Economy::set_owner(int region, int x, int y, int owner) {
    for (Market& market : markets_) {
        if (market.region != region) continue;
        for (Member& member : market.members)
            if (member.x == x && member.y == y) member.owner = owner;
    }
    for (auto& [key, member] : idle_)
        if (std::get<0>(key) == region && member.x == x && member.y == y) member.owner = owner;
}

std::map<int, int> Economy::take_payments() {
    std::map<int, int> taken;
    taken.swap(payments_);
    return taken;
}

const Member* Economy::member_at(int region, int x, int y) const {
    for (const Market& market : markets_) {
        if (market.region != region) continue;
        for (const Member& member : market.members)
            if (member.x == x && member.y == y) return &member;
    }
    return nullptr;
}

bool Economy::producing(int region, int x, int y) const {
    const Member* member = member_at(region, x, y);
    return member && std::any_of(member->lines.begin(), member->lines.end(),
                                 [](const Line& line) { return line.on; });
}

void Economy::sync(const world::World& world, const std::set<std::string>& technologies,
                   long long now) {
    std::set<Key> standing;
    for (int i = 0; i < world.region_count(); ++i)
        for (const world::PlacedBuilding& b : world.region(i).buildings())
            standing.insert({i, b.x, b.y, b.id});

    const auto closed = [&](const Market& m) {
        return standing.count({m.region, m.x, m.y, m.id}) == 0;
    };
    for (Market& market : markets_) {
        const bool shut = closed(market);
        auto& members = market.members;
        for (auto it = members.begin(); it != members.end();) {
            const Key key{market.region, it->x, it->y, it->id};
            if (shut || !standing.count(key)) {
                joined_.erase(key);
                // What it had on offer goes with it.
                for (auto& [id, good] : market.goods)
                    good.sellers.erase(
                        std::remove_if(good.sellers.begin(), good.sellers.end(),
                                       [&](const Offer& o) { return o.seller == it->number; }),
                        good.sellers.end());
                // A building left without a market keeps its lines and money.
                if (standing.count(key) && (!it->lines.empty() || it->cash != 0)) {
                    Member kept = *it;
                    kept.waiting.clear();
                    kept.countdowns.clear();
                    idle_[key] = std::move(kept);
                }
                it = members.erase(it);
            } else {
                ++it;
            }
        }
    }
    markets_.erase(std::remove_if(markets_.begin(), markets_.end(), closed), markets_.end());
    for (auto it = seen_.begin(); it != seen_.end();)
        it = standing.count(*it) ? std::next(it) : seen_.erase(it);
    for (auto it = idle_.begin(); it != idle_.end();)
        it = standing.count(it->first) ? std::next(it) : idle_.erase(it);
    for (auto it = demands_.begin(); it != demands_.end();)
        it = standing.count(it->first) ? std::next(it) : demands_.erase(it);
    update_demands(world, technologies);

    for (int i = 0; i < world.region_count(); ++i) {
        const world::Region& region = world.region(i);
        for (const world::PlacedBuilding& b : region.buildings()) {
            const Key key{i, b.x, b.y, b.id};
            if (!seen_.insert(key).second) continue;
            if (b.radius == 0) {
                if (Market* market = market_for(markets_, region, i, b)) {
                    market->members.push_back(join(key, b));
                    joined_.insert(key);
                }
                continue;
            }
            // A new market takes every building in its radius that no other has.
            Market market;
            market.region = i;
            market.x = b.x;
            market.y = b.y;
            market.id = b.id;
            market.check_in = registry_->economy().population_interval;
            market.founder = b.owner;
            market.founded = now;
            update_goods(market, technologies, now);
            for (const world::PlacedBuilding& other : region.buildings()) {
                const Key at{i, other.x, other.y, other.id};
                if (other.radius != 0 || joined_.count(at) || !world::in_market(b, other))
                    continue;
                market.members.push_back(join(at, other));
                joined_.insert(at);
            }
            markets_.push_back(std::move(market));
        }
    }

    for (Market& market : markets_) {
        market.dwellings = static_cast<int>(
            std::count_if(market.members.begin(), market.members.end(),
                          [](const Member& m) { return data::building_tag(m.id) == "dwel"; }));
    }
}

std::vector<float> Economy::activities() const {
    const auto gathered = [](const Market& m) {
        double sum = 0;
        for (const auto& [id, good] : m.goods) sum += static_cast<double>(good.demand);
        return sum;
    };
    double trades = 0, demand = 0;
    for (const Market& m : markets_) {
        trades += static_cast<double>(m.trades);
        demand += gathered(m);
    }
    const auto beside_average = [&](double own, double total) {
        return total > 0 ? own * static_cast<double>(markets_.size()) / total : 0.0;
    };
    std::vector<float> activities;
    for (const Market& m : markets_)
        activities.push_back(static_cast<float>(
            (3 * beside_average(static_cast<double>(m.trades), trades) +
             beside_average(gathered(m), demand)) /
            4));
    return activities;
}

double Economy::mean_price(const std::string& commodity) const {
    long long sum = 0;
    for (const Market& market : markets_) {
        const auto found = market.goods.find(commodity);
        if (found != market.goods.end()) sum += static_cast<int>(found->second.price);
    }
    return markets_.empty() ? 0.0
                            : static_cast<double>(sum) / static_cast<double>(markets_.size());
}

bool Economy::available(const std::string& commodity,
                        const std::set<std::string>& technologies) const {
    const auto it = episode_->commodities.find(commodity);
    if (it == episode_->commodities.end()) return false;
    const data::EpisodeCommodity& entry = it->second;
    if (!entry.research_required.empty() &&
        technologies.count(episode_id_ + "." + entry.research_required) == 0)
        return false;
    return entry.removed_by.empty() || !available(entry.removed_by, technologies);
}

void Economy::update_demands(const world::World& world,
                             const std::set<std::string>& technologies) {
    for (int i = 0; i < world.region_count(); ++i) {
        for (const world::PlacedBuilding& b : world.region(i).buildings()) {
            const auto wanted = episode_->demand.find(data::building_tag(b.id));
            if (wanted == episode_->demand.end()) continue;
            std::vector<std::string>& goods = demands_[{i, b.x, b.y, b.id}];
            for (const auto& [id, demand] : wanted->second) {
                if (std::find(goods.begin(), goods.end(), id) != goods.end() ||
                    !available(id, technologies))
                    continue;
                goods.push_back(id);
                // It takes the place of the good it replaces, if that is gone.
                const std::string& older = episode_->commodities.at(id).replaces;
                if (!older.empty() && !available(older, technologies))
                    goods.erase(std::remove(goods.begin(), goods.end(), older), goods.end());
            }
        }
    }
}

std::vector<DemandRow> Economy::demand_rows(
    int region, const world::PlacedBuilding& building,
    const std::set<std::string>& technologies, const Events* events) const {
    std::vector<DemandRow> rows;
    const auto goods = demands_.find({region, building.x, building.y, building.id});
    const auto wanted = episode_->demand.find(data::building_tag(building.id));
    if (goods == demands_.end() || wanted == episode_->demand.end()) return rows;

    const Market* market = market_at(region, building.x, building.y);
    const auto rate = [&](const std::string& id) {
        const auto found = wanted->second.find(id);
        if (found == wanted->second.end()) return 0.0f;
        int coins = found->second.coins;
        if (events && market) coins = events->demand_coins(*market, id, coins);
        return static_cast<float>(coins) / static_cast<float>(found->second.interval);
    };
    std::set<std::string> hidden;  // goods a newer one in the list stands in for
    std::vector<std::pair<std::string, float>> listed;
    for (const std::string& id : goods->second) {
        if (hidden.count(id)) continue;
        const std::string& older = episode_->commodities.at(id).replaces;
        float total = rate(id);
        if (!older.empty()) {
            total += rate(older);
            hidden.insert(older);
        }
        listed.emplace_back(id, total);
    }

    const std::vector<float>& levels = registry_->economy().demand_levels;
    for (const auto& [id, total] : listed) {
        const std::string& better = episode_->commodities.at(id).inferior_to;
        if (hidden.count(id) || (!better.empty() && available(better, technologies)))
            continue;
        int level = 0;
        for (const float least : levels) {
            if (least > total) break;
            ++level;
        }
        rows.push_back({id, std::max(level, 1)});
    }
    return rows;
}

std::vector<std::string> Economy::allowed_guards(
    const std::string& building, const std::set<std::string>& technologies) const {
    std::vector<std::string> allowed;
    for (const std::string& id : episode_->guards) {
        const data::Guard& guard = registry_->guard(id);
        if (guard.produced_by_building != building) continue;
        const std::vector<std::string>& weapons = guard.required_weapon;
        if (weapons.empty() ||
            std::any_of(weapons.begin(), weapons.end(), [&](const std::string& weapon) {
                return available(weapon, technologies);
            }))
            allowed.push_back(id);
    }
    return allowed;
}

void Economy::update_goods(Market& market, const std::set<std::string>& technologies,
                           long long now) const {
    for (const auto& [id, entry] : episode_->commodities) {
        const int base = registry_->commodity(id).base_price;
        if (base <= 0) continue;
        if (!available(id, technologies)) {
            market.goods.erase(id);
        } else if (!market.goods.count(id)) {
            MarketGood good = new_good(base);
            good.since = now;
            market.goods.emplace(id, std::move(good));
            // The good it improves on starts gathering demand afresh.
            const auto older = market.goods.find(entry.replaces);
            if (older != market.goods.end()) older->second.demand = 0;
        }
    }
}

const Market* Economy::market_hub(int region, int x, int y) const {
    for (const Market& market : markets_)
        if (market.region == region && market.x == x && market.y == y) return &market;
    return nullptr;
}

const Market* Economy::market_at(int region, int x, int y) const {
    if (const Market* hub = market_hub(region, x, y)) return hub;
    for (const Market& market : markets_) {
        if (market.region != region) continue;
        for (const Member& member : market.members)
            if (member.x == x && member.y == y) return &market;
    }
    return nullptr;
}

std::optional<int> Economy::guard_price(const Market& market, const std::string& guard,
                                        const std::set<std::string>& technologies) const {
    const data::Guard& type = registry_->guard(guard);
    if (!type.produced_by_building.empty() &&
        std::none_of(market.members.begin(), market.members.end(), [&](const Member& m) {
            return data::building_tag(m.id) == type.produced_by_building;
        }))
        return std::nullopt;
    // The dearer its cheapest weapon, the dearer the guard.
    double ratio = 0.0;
    bool armed = type.required_weapon.empty();
    for (const std::string& weapon : type.required_weapon) {
        const auto found = market.goods.find(weapon);
        if (!available(weapon, technologies) || found == market.goods.end()) continue;
        const double here = static_cast<double>(found->second.price) / found->second.base;
        if (ratio == 0.0 || here < ratio) ratio = here;
        armed = true;
    }
    if (!armed) return std::nullopt;
    return std::max(1, static_cast<int>(type.cost * (ratio + 1.0)));
}

void Economy::retier(const world::World& world, int region, int x, int y,
                     const std::string& id) {
    for (Market& market : markets_) {
        if (market.region != region || market.x != x || market.y != y) continue;
        const world::Region& map = world.region(region);
        const world::PlacedBuilding* hub = map.building_with_corner(x, y);
        if (!hub || hub->id != id) continue;
        seen_.erase({region, x, y, market.id});
        seen_.insert({region, x, y, id});
        market.id = id;
        // The wider radius takes in what no other market has.
        for (const world::PlacedBuilding& other : map.buildings()) {
            const Key at{region, other.x, other.y, other.id};
            if (other.radius != 0 || joined_.count(at) || !world::in_market(*hub, other))
                continue;
            market.members.push_back(join(at, other));
            joined_.insert(at);
            seen_.insert(at);
            if (data::building_tag(other.id) == "dwel") ++market.dwellings;
        }
    }
}

bool Economy::dwellings_want(const std::string& commodity) const {
    const auto wanted = episode_->demand.find("dwel");
    return wanted != episode_->demand.end() && wanted->second.count(commodity) != 0;
}

bool Economy::outdated(const Market& market, const std::string& commodity) const {
    const auto entry = episode_->commodities.find(commodity);
    // A market's goods are the available ones.
    return entry != episode_->commodities.end() && !entry->second.inferior_to.empty() &&
           market.goods.count(entry->second.inferior_to) != 0;
}

bool Economy::demanded(const Market& market, const std::string& commodity) const {
    const bool old = outdated(market, commodity);
    for (const Member& member : market.members) {
        const auto wanted = episode_->demand.find(data::building_tag(member.id));
        if (!old && wanted != episode_->demand.end() && wanted->second.count(commodity))
            return true;
        // Or a workshop needs it for something.
        for (const Line& line : member.lines)
            for (const data::RecipeInput& input :
                 episode_->commodities.at(line.commodity).inputs)
                if (input.commodity == commodity) return true;
    }
    return false;
}

bool Economy::produced(const Market& market, const std::string& commodity) const {
    const auto entry = episode_->commodities.find(commodity);
    if (entry == episode_->commodities.end()) return false;
    return std::any_of(market.members.begin(), market.members.end(), [&](const Member& m) {
        return data::building_tag(m.id) == entry->second.produced_by_building;
    });
}

void Economy::tick(world::World& world, const std::set<std::string>& technologies,
                   Random& random, long long now, Traders* traders, const Events* events) {
    sync(world, technologies, now);
    int largest = 0;
    for (const Market& market : markets_) largest = std::max(largest, market.dwellings);
    for (Market& market : markets_) {
        Tick tick{market, world.region(market.region), technologies, largest, random, now,
                  traders, events};
        run(tick);
    }
}

void Economy::civil_war(world::World& world, int region, float share, Random& random) {
    world::Region& map = world.region(region);
    for (Market& market : markets_) {
        if (market.region != region) continue;
        const int before = market.dwellings;
        int lost = rounded_by_chance(share * static_cast<float>(before), random);
        while (lost-- > 0 && market.dwellings > 0) remove_house(market, map, random);
        if (market.dwellings == before) continue;
        const world::PlacedBuilding* hub = map.building_with_corner(market.x, market.y);
        house_events_.push_back(
            {false, region, market.x, market.y, hub ? hub->owner : 0, false});
    }

    std::vector<Key> outside;
    for (const world::PlacedBuilding& b : map.buildings()) {
        const Key key{region, b.x, b.y, b.id};
        if (data::building_tag(b.id) == "dwel" && !joined_.count(key)) outside.push_back(key);
    }
    int lost = rounded_by_chance(share * static_cast<float>(outside.size()), random);
    while (lost-- > 0 && !outside.empty()) {
        const Key house = random.draw(outside);
        map.remove_building(std::get<1>(house), std::get<2>(house));
        seen_.erase(house);
        demands_.erase(house);
    }
}

void Economy::destroy_unowned_offers(int region, const std::string& commodity) {
    for (Market& market : markets_) {
        if (market.region != region) continue;
        const auto found = market.goods.find(commodity);
        if (found == market.goods.end()) continue;
        // Buildings are numbered from 1; merchants have numbers below zero.
        std::erase_if(found->second.sellers,
                      [](const Offer& o) { return o.seller > 0 && o.owner == 0; });
    }
}

std::vector<HouseEvent> Economy::take_house_events() {
    std::vector<HouseEvent> taken;
    taken.swap(house_events_);
    return taken;
}

void Economy::run(Tick& tick) {
    Market& market = tick.market;

    update_goods(market, tick.technologies, tick.now);  // they follow the advances
    for (auto& [id, good] : market.goods) {
        good.workshop_want = 0;
        good.merchant_want = 0;
        good.demand_cap_units = 0;
        good.pool_before = good.pool;
    }
    if (tick.traders) tick.traders->sell(market);

    const auto is = [&](const Member& member, const char* type) {
        return registry_->building(member.id).type == type;
    };
    for (Member& member : market.members) {
        if (!is(member, "bres")) continue;
        update_lines(tick, member);
        run_resource(tick, member);
    }
    // Workshops on strike make nothing and stop asking for inputs.
    const bool struck = tick.events && tick.events->struck(market);
    for (Member& member : market.members) {
        if (!is(member, "bpro")) continue;
        update_lines(tick, member);
        if (struck) member.waiting.clear();
        else run_workshop(tick, member);
    }
    if (tick.traders) tick.traders->buy(market);
    for (Member& member : market.members)
        if (is(member, "bpro") && !struck) order_inputs(tick, member);
    for (Member& member : market.members) add_demand(tick, member);

    // A newer good takes the money waiting for the one it replaces.
    for (auto& [id, good] : market.goods) {
        const std::string& older = episode_->commodities.at(id).replaces;
        const auto found = market.goods.find(older);
        if (found == market.goods.end()) continue;
        good.pool += found->second.pool;
        found->second.pool = 0;
    }

    trade(tick);

    const data::EconomyConfig& config = registry_->economy();
    for (auto& [id, good] : market.goods)
        update_price(good, config, market.dwellings, tick.largest, tick.random.below(701));
    for (auto& [id, good] : market.goods) {
        gather_demand(good, config.demand_reset_ticks);
        close_tick(good, config);
    }

    if (market.check_in > 0) {
        --market.check_in;
    } else {
        market.check_in = config.population_interval;
        check_population(tick);
    }
}

double Economy::living_standard(const Market& market) const {
    const auto wanted = episode_->demand.find("dwel");
    if (wanted == episode_->demand.end()) return 0.0;
    const data::EconomyConfig& config = registry_->economy();

    // Each good scores by how cheap it is and how much of it lies unsold.
    double sum = 0.0;
    int count = 0;
    double highest = 0.0, previous = 0.0;  // the running maximum and the one before
    double lowest = -1.0;
    std::string highest_id, previous_id, lowest_id;
    for (const auto& [id, demand] : wanted->second) {
        const auto found = market.goods.find(id);
        if (found == market.goods.end()) continue;
        const MarketGood& good = found->second;
        const double surplus =
            std::min(static_cast<double>(config.surplus_weight) *
                         static_cast<double>(good.sellers.size()),
                     static_cast<double>(config.surplus_weight_max));
        const double value = static_cast<double>(good.base) /
                             std::max(static_cast<int>(good.price), 1) * (surplus + 1.0);
        ++count;
        sum += value;
        if (value > highest) {
            previous = highest;
            previous_id = highest_id;
            highest = value;
            highest_id = id;
        }
        if (value < lowest || lowest < 0.0) {
            lowest = value;
            lowest_id = id;
        }
    }

    // The worst good is forgiven unless it is food, and the best counts only as
    // much as the best seen before it.
    if (!lowest_id.empty() && !registry_->commodity(lowest_id).food) {
        sum -= lowest;
        --count;
    }
    if (!highest_id.empty()) {
        if (!previous_id.empty()) {
            sum -= highest - previous;
        } else {
            sum -= highest;
            --count;
        }
    }
    return count != 0 ? sum / count : sum;
}

void Economy::check_population(Tick& tick) {
    Market& market = tick.market;
    const double standard = living_standard(market);
    const int before = market.dwellings;
    if (standard > static_cast<double>(episode_->growth_threshold)) {
        add_house(tick);
        add_house(tick);
    } else if (standard < static_cast<double>(episode_->decline_threshold)) {
        remove_house(market, tick.region, tick.random);
    }
    if (market.dwellings == before) return;

    const world::PlacedBuilding* hub = tick.region.building_with_corner(market.x, market.y);
    house_events_.push_back({market.dwellings > before, market.region, market.x, market.y,
                             hub ? hub->owner : 0});
}

void Economy::add_house(Tick& tick) {
    Market& market = tick.market;
    const std::string id = data::building_culture(market.id) + ".dwel";
    const auto type = registry_->buildings().find(id);
    if (type == registry_->buildings().end()) return;
    const world::PlacedBuilding* hub = tick.region.building_with_corner(market.x, market.y);
    if (!hub) return;

    // The houses are drawn towards the middle of those already there.
    world::Tile middle = hub->centre();
    if (market.dwellings > 0) {
        world::Tile sum;
        for (const Member& member : market.members) {
            if (data::building_tag(member.id) != "dwel") continue;
            sum.x += member.x;
            sum.y += member.y;
        }
        middle = {sum.x / market.dwellings, sum.y / market.dwellings};
    }
    const auto drawn_in = [pull = registry_->economy().house_centre_pull](int from, int to) {
        return static_cast<int>(static_cast<float>(from) * (1.0f - pull) +
                                static_cast<float>(to) * pull + 0.5f);
    };
    const auto clear = [&](world::Tile tile) {
        return world::site_clear(tick.region, type->second, tile.x, tile.y);
    };

    std::vector<world::Tile> tiles = world::radius_tiles(*hub);
    std::optional<world::Tile> site, fallback;
    while (!site && !tiles.empty()) {
        const world::Tile drawn = tick.random.draw(tiles);
        const world::Tile nearer{drawn_in(drawn.x, middle.x), drawn_in(drawn.y, middle.y)};
        if (world::in_radius(*hub, nearer) && clear(nearer))
            site = nearer;
        else if (!fallback && clear(drawn))
            fallback = drawn;
    }
    if (!site) site = fallback;
    if (!site) return;

    world::PlacedBuilding house = world::make_placed(id, type->second, site->x, site->y);
    house.rotation = tick.random.below(4);
    const Member member = new_member(house);
    const Key key{market.region, house.x, house.y, house.id};
    put_up(tick.region, *registry_, type->second, std::move(house));
    market.members.push_back(member);
    joined_.insert(key);
    seen_.insert(key);
    ++market.dwellings;
}

void Economy::remove_house(Market& market, world::Region& region, Random& random) {
    if (market.dwellings <= 0) return;
    int skip = random.below(market.dwellings);
    for (auto it = market.members.begin(); it != market.members.end(); ++it) {
        if (data::building_tag(it->id) != "dwel" || skip-- > 0) continue;
        const Key key{market.region, it->x, it->y, it->id};
        region.remove_building(it->x, it->y);
        joined_.erase(key);
        seen_.erase(key);
        market.members.erase(it);
        --market.dwellings;
        return;
    }
}

void Economy::update_lines(Tick& tick, Member& member) {
    for (auto it = member.lines.begin(); it != member.lines.end();) {
        if (tick.market.goods.count(it->commodity)) {
            ++it;
            continue;
        }
        stop_waiting(member, it->commodity);
        it = member.lines.erase(it);
    }
    add_lines(member, tick.technologies);
}

void Economy::add_lines(Member& member, const std::set<std::string>& technologies) const {
    const std::string tag = data::building_tag(member.id);
    for (const auto& [id, entry] : episode_->commodities) {
        if (entry.produced_by_building != tag || !available(id, technologies) ||
            registry_->commodity(id).base_price <= 0)
            continue;
        const bool present =
            std::any_of(member.lines.begin(), member.lines.end(),
                        [&](const Line& line) { return line.commodity == id; });
        if (present) continue;
        Line line;
        line.commodity = id;
        for (const data::RecipeInput& input : entry.inputs)
            line.missing[input.commodity] = input.amount;
        member.lines.push_back(std::move(line));
    }
}

int Economy::price_of(const Market& market, const std::string& commodity) const {
    const auto found = market.goods.find(commodity);
    return found != market.goods.end() ? static_cast<int>(found->second.price)
                                       : registry_->commodity(commodity).base_price;
}

int Economy::cost(const Tick& tick, const std::string& commodity) const {
    int margin = making_cost(registry_->commodity(commodity).base_price);
    for (const data::RecipeInput& input : episode_->commodities.at(commodity).inputs)
        margin -= input.amount * making_cost(registry_->commodity(input.commodity).base_price);
    const int largest = std::max(tick.largest, 1);
    return static_cast<int>(static_cast<float>(margin * (2 * largest + tick.market.dwellings)) /
                            static_cast<float>(2 * largest));
}

bool Economy::profitable(Tick& tick, const std::string& commodity, float margin) const {
    int spent = cost(tick, commodity);
    for (const data::RecipeInput& input : episode_->commodities.at(commodity).inputs)
        spent += input.amount * price_of(tick.market, input.commodity);
    const float r = margin > 0 ? tick.random.fraction() * margin : 0.0f;
    return price_of(tick.market, commodity) >
           spent + static_cast<int>(static_cast<float>(spent) * r);
}

int Economy::production_time(const Market& market, const std::string& commodity) const {
    const int base = registry_->commodity(commodity).base_price;
    const int rate = episode_->commodities.at(commodity).rate;
    return static_cast<int>(static_cast<double>(base) /
                            std::max(price_of(market, commodity), 1) * rate);
}

void Economy::pay(Member& member, int coins) {
    member.cash += coins;
    if (member.owner != 0) payments_[member.owner] += coins;
}

void Economy::finish_unit(Tick& tick, Member& member, const std::string& commodity) {
    pay(member, -cost(tick, commodity));
    tick.market.goods.at(commodity).sellers.push_back(
        {member.number, member.owner, tick.market.region});
}

void Economy::run_resource(Tick& tick, Member& member) {
    const data::Building& building = registry_->building(member.id);
    for (Line& line : member.lines) {
        // Blight, earthquake or typhoon: the unit in hand is not finished.
        if (tick.events && tick.events->halted(tick.market, building)) {
            line.on = false;
            continue;
        }
        const std::deque<float>& history = tick.market.goods.at(line.commodity).history;
        // Worth working: it pays now, or its price has been going up.
        const auto worthwhile = [&] {
            return profitable(tick, line.commodity,
                              registry_->economy().resource_profit_margin) ||
                   (!history.empty() && history.back() - history.front() > 0);
        };
        if (line.on) {
            if (line.countdown > 0) --line.countdown;
            if (line.countdown >= 1) continue;
            finish_unit(tick, member, line.commodity);
            if (!worthwhile()) {
                line.on = false;
                continue;
            }
        } else {
            if (!worthwhile()) continue;
            line.on = true;
        }
        int time = production_time(tick.market, line.commodity);
        if (tick.events)
            time = tick.events->resource_time(tick.market, building, line.commodity, time);
        line.duration = line.countdown = time;
    }
}

void Economy::run_workshop(Tick& tick, Member& member) {
    for (Line& line : member.lines) {
        // The player's lines that are not automatic stay as they were set.
        // A line its owner has set works whether or not it pays.
        const bool manual = member.owner != 0 && !line.automatic;
        if (!line.on) {
            if (manual || !profitable(tick, line.commodity, 0.0f)) continue;
            line.on = true;
            if (line.countdown < 1)
                line.duration = line.countdown =
                    production_time(tick.market, line.commodity);
            continue;
        }
        if (line.countdown > 0) --line.countdown;
        if (!line.missing.empty() || line.countdown >= 1) continue;
        finish_unit(tick, member, line.commodity);
        if (manual || profitable(tick, line.commodity, 0.0f)) {
            line.duration = line.countdown = production_time(tick.market, line.commodity);
        } else {
            line.on = false;
            stop_waiting(member, line.commodity);
        }
        for (const data::RecipeInput& input :
             episode_->commodities.at(line.commodity).inputs)
            line.missing[input.commodity] = input.amount;
    }
}

void Economy::order_inputs(Tick& tick, Member& member) {
    for (const Line& line : member.lines) {
        if (!line.on) continue;
        for (const auto& [input, amount] : line.missing) {
            const auto found = tick.market.goods.find(input);
            if (found == tick.market.goods.end()) continue;
            found->second.workshop_want += static_cast<int>(found->second.price) * amount;
            std::deque<std::string>& queue = member.waiting[input];
            if (std::find(queue.begin(), queue.end(), line.commodity) == queue.end())
                queue.push_back(line.commodity);
        }
    }
    for (const auto& [input, queue] : member.waiting) {
        const auto found = tick.market.goods.find(input);
        if (found != tick.market.goods.end() && !queue.empty())
            join_buyers(found->second, member.number);
    }
}

void Economy::add_demand(Tick& tick, Member& member) {
    const auto wanted = episode_->demand.find(data::building_tag(member.id));
    if (wanted == episode_->demand.end()) return;
    const int units = registry_->building(member.id).demand_units;
    // Under iconoclasm temples ask for nothing, and their countdowns stand still.
    const bool idle = tick.events && registry_->building(member.id).religion &&
                      tick.events->temples_idle(tick.market);
    for (const auto& [id, demand] : wanted->second) {
        const auto found = tick.market.goods.find(id);
        if (found == tick.market.goods.end()) {
            member.countdowns.erase(id);
            continue;
        }
        MarketGood& good = found->second;
        // Buildings still pay for an outdated good, but add no room to save up.
        if (!outdated(tick.market, id)) good.demand_cap_units += units;
        int& countdown = member.countdowns.emplace(id, demand.interval).first->second;
        if (idle) continue;
        if (countdown <= 1) {
            good.pool += tick.events
                             ? tick.events->demand_coins(tick.market, id, demand.coins)
                             : demand.coins;
            countdown = std::max(
                1, static_cast<int>(good.price / static_cast<float>(good.base) *
                                    static_cast<float>(demand.interval)));
        } else {
            --countdown;
        }
    }
}

void Economy::trade(Tick& tick) {
    const auto member_of = [&](int number) -> Member* {
        for (Member& member : tick.market.members)
            if (member.number == number) return &member;
        return nullptr;
    };
    for (auto& [id, good] : tick.market.goods) {
        if (static_cast<int>(good.price) <= good.pool) join_buyers(good, kLocalConsumer);
        const std::string& commodity = id;
        Buyers buyers;
        buyers.wants = [&](int number) {
            if (number < 0)
                return tick.traders && tick.traders->wants(tick.market, number, commodity);
            const Member* member = member_of(number);
            if (!member) return false;
            const auto queue = member->waiting.find(commodity);
            return queue != member->waiting.end() && !queue->second.empty();
        };
        buyers.owner_of = [&](int number) {
            if (number < 0) return tick.traders ? tick.traders->family_of(number) : 0;
            const Member* member = member_of(number);
            return member ? member->owner : 0;
        };
        match(good, buyers, [&](int buyer, const Offer& offer, int price) {
            const int buyers_family = buyer == kLocalConsumer ? 0 : buyers.owner_of(buyer);
            const bool outside = offer.owner != 0 && offer.owner != buyers_family;
            if (outside)
                sales_.push_back(
                    {commodity, tick.market.region, offer.origin, offer.owner, price});
            if (tick.traders && (buyer < 0 || offer.seller < 0))
                tick.traders->traded(commodity, buyer, offer, price);
            if (outside) ++tick.market.trades;
            if (Member* seller = member_of(offer.seller)) pay(*seller, price);
            Member* member = buyer == kLocalConsumer ? nullptr : member_of(buyer);
            if (!member) return;
            pay(*member, -price);
            // The unit goes to the line that has waited longest.
            std::deque<std::string>& queue = member->waiting.at(commodity);
            const std::string made = queue.front();
            queue.pop_front();
            for (Line& line : member->lines) {
                if (line.commodity != made) continue;
                const auto need = line.missing.find(commodity);
                if (need == line.missing.end()) break;
                if (--need->second <= 0) line.missing.erase(need);
                else queue.push_back(made);
                break;
            }
        });
    }
}

}  // namespace opente::sim
