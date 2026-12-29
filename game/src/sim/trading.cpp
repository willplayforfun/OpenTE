#include "sim/trading.h"

#include <algorithm>

#include "data/building_id.h"
#include "sim/shuttle.h"

namespace opente::sim {

namespace {

// Indices into the abilities table.
constexpr int kMilitaryKickbacks = 5;
constexpr int kFamineRelief = 6;
constexpr int kPriceGouging = 7;
constexpr int kMarketeering = 8;
constexpr int kHonestReputation = 9;

/// A building of the market with this tag, or null.
const world::PlacedBuilding* building_of(const TravelMap& map, const Market& market,
                                         const std::string& tag) {
    for (const Member& member : market.members)
        if (data::building_tag(member.id) == tag)
            return map.world.region(market.region).building_with_corner(member.x, member.y);
    return nullptr;
}

}  // namespace

world::Tile standing_tile(const world::Region& region, world::Network network,
                          const world::PlacedBuilding& b) {
    if (network == world::Network::Deep || network == world::Network::Canal) {
        for (int x = b.x; x < b.x + b.width; ++x)
            for (int y = b.y; y < b.y + b.height; ++y)
                if (region.is_open_sea(x, y)) return {x, y};
        for (int x = b.x; x < b.x + b.width; ++x)
            for (int y = b.y; y < b.y + b.height; ++y)
                if (region.is_water(x, y) && region.sea_beside(x, y)) return {x, y};
    }
    for (int y = b.y; y < b.y + b.height; ++y) {
        for (int x = b.x; x < b.x + b.width; ++x) {
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    if ((dx == 0 && dy == 0) || !region.contains(x + dx, y + dy)) continue;
                    const auto path =
                        world::find_path(region, network, {x, y}, {x + dx, y + dy});
                    if (path && !path->empty()) return {x, y};
                }
            }
        }
    }
    return {b.x, b.y};
}

std::string market_name(const world::World& world, const data::DataRegistry& registry,
                        const Economy& economy, const MarketRef& market) {
    const world::PlacedBuilding* b =
        world.region(market.region).building_with_corner(market.x, market.y);
    if (b && !b->name.empty()) return b->name;
    const Market* hub = economy.market_hub(market.region, market.x, market.y);
    return hub ? registry.building(hub->id).name : std::string();
}

bool has_depot(const data::DataRegistry& registry, const std::string& episode,
               const Market& market, const std::string& transporter) {
    const auto* stats = registry.transporter_stats(transporter, episode);
    if (!stats) return false;
    if (stats->site == "none") return true;
    return std::any_of(market.members.begin(), market.members.end(),
                       [&](const Member& m) { return data::building_tag(m.id) == stats->site; });
}

const world::PlacedBuilding* stopping_place(const TravelMap& map, const Economy& economy,
                                            const MarketRef& market,
                                            const std::string& transporter) {
    const Market* found = economy.market_hub(market.region, market.x, market.y);
    if (!found) return nullptr;
    const world::Region& region = map.world.region(market.region);
    const auto* stats = map.registry.transporter_stats(transporter, map.episode);
    if (stats) {
        const std::string site = stats->site == "none" ? "cara" : stats->site;
        if (const world::PlacedBuilding* depot = building_of(map, *found, site)) return depot;
    }
    // Any depot that takes it in will do to reach the market.
    const world::Network network = network_of(map, transporter);
    for (const Member& member : found->members) {
        const data::Building& type = map.registry.building(member.id);
        if (type.type == "bdep" && data::building_tag(member.id) != "head" &&
            world::accepts(type.category, network))
            return region.building_with_corner(member.x, member.y);
    }
    return region.building_with_corner(market.x, market.y);
}

bool markets_linked(const TravelMap& map, const Economy& economy, const MarketRef& from,
                    const MarketRef& to, const std::string& transporter) {
    const world::PlacedBuilding* a = stopping_place(map, economy, from, transporter);
    const world::PlacedBuilding* b = stopping_place(map, economy, to, transporter);
    if (!a || !b) return false;
    const world::Network network = network_of(map, transporter);
    return can_travel(map, network, from.region,
                      standing_tile(map.world.region(from.region), network, *a), to.region,
                      standing_tile(map.world.region(to.region), network, *b));
}

std::map<std::string, int> goods_on_offer(const Economy& economy, int merchant) {
    const int number = -merchant - 1;
    std::map<std::string, int> offered;
    for (const Market& market : economy.markets())
        for (const auto& [id, good] : market.goods)
            for (const Offer& offer : good.sellers)
                if (offer.seller == number) ++offered[id];
    return offered;
}

const Market* market_of(const Economy& economy, const Merchant& merchant) {
    if (!merchant.inside || !merchant.inside->signpost.empty()) return nullptr;
    return economy.market_at(merchant.region, merchant.inside->x, merchant.inside->y);
}

// --- MerchantTrade ----------------------------------------------------------

Merchant* MerchantTrade::trader(int number) {
    const int index = -number - 1;
    if (index < 0 || index >= static_cast<int>(c_.merchants.size())) return nullptr;
    return &c_.merchants[static_cast<std::size_t>(index)];
}

int MerchantTrade::number_of(const Merchant& merchant) const {
    return -static_cast<int>(&merchant - c_.merchants.data()) - 1;
}

bool MerchantTrade::has(const Merchant& merchant, int ability) const {
    return (merchant.abilities & (1u << ability)) != 0;
}

int MerchantTrade::family_of(int number) const {
    const int index = -number - 1;
    if (index < 0 || index >= static_cast<int>(c_.merchants.size())) return 0;
    return c_.merchants[static_cast<std::size_t>(index)].owner;
}

Order* MerchantTrade::order_at(Merchant& merchant, const Market& market) {
    if (merchant.orders.empty() || !merchant.via.empty() ||
        market_of(c_.economy, merchant) != &market)
        return nullptr;
    Order& order = merchant.orders.front();
    const MarketRef here{market.region, market.x, market.y};
    return order.stop.market && *order.stop.market == here ? &order : nullptr;
}

void MerchantTrade::pay(Merchant& merchant, int coins) {
    merchant.earnings += coins;
    merchant.lifetime_earnings += coins;
    c_.money(merchant.owner, coins);
    if (coins > 0) c_.paid(static_cast<int>(&merchant - c_.merchants.data()));
}

int MerchantTrade::offered(const Merchant& merchant) const {
    int count = 0;
    for (const auto& [id, units] :
         goods_on_offer(c_.economy, static_cast<int>(&merchant - c_.merchants.data())))
        count += units;
    return count;
}

void MerchantTrade::change_transporter(Merchant& merchant, const Market& market,
                                       const Stop& stop) {
    if (stop.transporter.empty() || stop.transporter == merchant.transporter ||
        !has_depot(c_.map.registry, c_.map.episode, market, stop.transporter))
        return;
    trade_in(merchant, market, stop.transporter);
}

void MerchantTrade::trade_in(Merchant& merchant, const Market& market,
                             const std::string& transporter) {
    const data::DataRegistry& registry = c_.map.registry;
    const auto* next = registry.transporter_stats(transporter, c_.map.episode);
    const auto* last = registry.transporter_stats(merchant.transporter, c_.map.episode);
    if (!next) return;
    // The old one is traded in for a little less than it cost.
    const double old_cost = last ? last->cost : 0;
    const float lost = registry.economy().transporter_depreciation;
    const int price = next->cost - static_cast<int>(old_cost - old_cost * lost);
    if (price != 0) pay(merchant, -price);
    if (price > 0) {
        c_.events.push_back({TradeEvent::Kind::Spent,
                             static_cast<int>(&merchant - c_.merchants.data()), {}, {}});
    }
    merchant.transporter = transporter;
    halt(merchant);
    merchant.speed = 0;

    // It moves to where the new one waits.
    const MarketRef here{market.region, market.x, market.y};
    const world::PlacedBuilding* place =
        stopping_place(c_.map, c_.economy, here, merchant.transporter);
    if (!place) return;
    const world::Tile tile =
        standing_tile(c_.map.world.region(market.region),
                      network_of(c_.map, merchant.transporter), *place);
    merchant.tile = tile;
    merchant.x = tile.x + 0.5;
    merchant.y = tile.y + 0.5;
    merchant.inside = Stay{place->x, place->y, place->width, place->height, {}};
}

void MerchantTrade::change_guards(Merchant& merchant, const Market& market,
                                  const Stop& stop) {
    // Taking a guard on and letting one go each cost twice its listed cost.
    const auto charge = [&](const std::string& id) {
        pay(merchant, -2 * c_.map.registry.guard(id).cost);
    };
    // Those over the order's count go, the longest serving of a kind first.
    std::map<std::string, int> held;
    for (const std::string& id : merchant.guards) ++held[id];
    for (const auto& [id, count] : held) {
        const auto wanted = stop.guards.find(id);
        const int keep = wanted == stop.guards.end() ? 0 : wanted->second;
        for (int have = count; have > keep; --have) {
            merchant.guards.erase(
                std::find(merchant.guards.begin(), merchant.guards.end(), id));
            charge(id);
        }
    }
    for (const auto& [id, count] : stop.guards) {
        if (!c_.economy.guard_price(market, id, c_.technologies)) continue;
        for (int have = held[id]; have < count; ++have) {
            merchant.guards.push_back(id);
            charge(id);
        }
    }
}

void MerchantTrade::sell(Market& market) {
    const data::EconomyConfig& config = c_.map.registry.economy();
    for (Merchant& merchant : c_.merchants) {
        Order* order = order_at(merchant, market);
        if (!order) continue;
        order->active = true;
        if (++order->waited > config.merchant_impatience_ticks) {
            order->waited = 0;
            c_.events.push_back(
                {TradeEvent::Kind::Impatient,
                 static_cast<int>(&merchant - c_.merchants.data()),
                 market_name(c_.map.world, c_.map.registry, c_.economy, *order->stop.market),
                 {}});
        }
        change_transporter(merchant, market, order->stop);
        change_guards(merchant, market, order->stop);

        const int number = number_of(merchant);
        for (auto it = merchant.cargo.begin(); it != merchant.cargo.end();) {
            const auto found = market.goods.find(it->first);
            const auto target = order->stop.cargo.find(it->first);
            const int keep = target == order->stop.cargo.end() ? 0 : target->second;
            for (; found != market.goods.end() && it->second > keep; --it->second) {
                MarketGood& good = found->second;
                good.sellers.push_back({number, merchant.owner});
                const int price = static_cast<int>(good.price);
                if (has(merchant, kMarketeering) && c_.economy.dwellings_want(it->first))
                    good.pool += price * c_.map.registry.ability(kMarketeering).bonus / 100;
                if (has(merchant, kPriceGouging)) {
                    // More money waiting for the good than units of it on offer.
                    const long long age = std::max(1LL, c_.now - good.since);
                    const long long money =
                        good.demand / age + good.workshop_want + good.merchant_want + good.pool;
                    if (money / std::max(price, 1) >=
                        static_cast<long long>(good.sellers.size()))
                        pay(merchant,
                            price * c_.map.registry.ability(kPriceGouging).bonus / 100);
                }
            }
            it = it->second > 0 ? std::next(it) : merchant.cargo.erase(it);
        }
    }
}

void MerchantTrade::buy(Market& market) {
    for (Merchant& merchant : c_.merchants) {
        Order* order = order_at(merchant, market);
        if (!order) continue;
        const int number = number_of(merchant);
        for (const auto& [id, target] : order->stop.cargo) {
            const auto found = market.goods.find(id);
            const int wanted = target - (merchant.cargo.count(id) ? merchant.cargo.at(id) : 0);
            if (found == market.goods.end() || wanted <= 0) continue;
            MarketGood& good = found->second;
            if (has(merchant, kHonestReputation)) {
                join_buyers_ahead(good, number, [&](int other) {
                    const Merchant* them = other < 0 ? trader(other) : nullptr;
                    return them && has(*them, kHonestReputation);
                });
            } else {
                join_buyers(good, number);
            }
            good.merchant_want += static_cast<int>(good.price) * wanted;
        }
    }
}

bool MerchantTrade::wants(const Market& market, int number, const std::string& commodity) {
    Merchant* merchant = trader(number);
    if (!merchant) return false;
    const Order* order = order_at(*merchant, market);
    if (!order) return false;
    const auto target = order->stop.cargo.find(commodity);
    const auto held = merchant->cargo.find(commodity);
    return target != order->stop.cargo.end() &&
           target->second > (held == merchant->cargo.end() ? 0 : held->second);
}

void MerchantTrade::traded(const std::string& commodity, int buyer, const Offer& offer,
                           int price) {
    if (Merchant* seller = offer.seller < 0 ? trader(offer.seller) : nullptr) {
        // Some merchants are paid extra for selling to other families.
        int extra = 0;
        const int buyers_family = buyer < 0 ? family_of(buyer) : 0;
        if (offer.owner != 0 && buyers_family != offer.owner) {
            const data::Commodity& good = c_.map.registry.commodity(commodity);
            if (good.military && has(*seller, kMilitaryKickbacks))
                extra += c_.map.registry.ability(kMilitaryKickbacks).bonus;
            if (good.food && has(*seller, kFamineRelief))
                extra += c_.map.registry.ability(kFamineRelief).bonus;
        }
        pay(*seller, price + price * extra / 100);
    }
    if (Merchant* bought = buyer < 0 ? trader(buyer) : nullptr) {
        pay(*bought, -price);
        ++bought->cargo[commodity];
    }
}

bool MerchantTrade::complete(const Merchant& merchant, const Order& order) const {
    if (offered(merchant) > 0) return false;
    const Market* market =
        c_.economy.market_hub(order.stop.market->region, order.stop.market->x,
                              order.stop.market->y);
    int held = 0;
    for (const auto& [id, count] : merchant.cargo) {
        held += count;
        const auto target = order.stop.cargo.find(id);
        if (count > (target == order.stop.cargo.end() ? 0 : target->second)) return false;
    }
    for (const auto& [id, target] : order.stop.cargo) {
        const auto found = merchant.cargo.find(id);
        if ((found == merchant.cargo.end() ? 0 : found->second) < target) return false;
    }
    const auto* stats =
        c_.map.registry.transporter_stats(merchant.transporter, c_.map.episode);
    if (stats && held > stats->capacity) return false;
    if (!market) return true;
    if (!order.stop.transporter.empty() && order.stop.transporter != merchant.transporter &&
        has_depot(c_.map.registry, c_.map.episode, *market, order.stop.transporter))
        return false;
    std::map<std::string, int> guards;
    for (const std::string& id : merchant.guards) ++guards[id];
    for (const auto& [id, count] : order.stop.guards) {
        if (guards[id] < count && c_.economy.guard_price(*market, id, c_.technologies))
            return false;
    }
    for (const auto& [id, have] : guards) {
        const auto wanted = order.stop.guards.find(id);
        if (have > (wanted == order.stop.guards.end() ? 0 : wanted->second)) return false;
    }
    return true;
}

void MerchantTrade::take_back(Merchant& merchant, bool staying) {
    const int number = number_of(merchant);
    for (Market& market : c_.economy.trading_markets()) {
        for (auto& [id, good] : market.goods) {
            const auto mine = std::remove_if(good.sellers.begin(), good.sellers.end(),
                                             [&](const Offer& o) { return o.seller == number; });
            const int count = static_cast<int>(good.sellers.end() - mine);
            good.sellers.erase(mine, good.sellers.end());
            if (count > 0) merchant.cargo[id] += count;
            good.buyers.erase(std::remove(good.buyers.begin(), good.buyers.end(), number),
                              good.buyers.end());
        }
    }
    if (staying) return;
    // What there is no room for is lost, the cheapest goods first.
    const auto* stats =
        c_.map.registry.transporter_stats(merchant.transporter, c_.map.episode);
    if (!stats) return;
    int excess = -stats->capacity;
    for (const auto& [id, count] : merchant.cargo) excess += count;
    while (excess > 0) {
        auto cheapest = merchant.cargo.end();
        for (auto it = merchant.cargo.begin(); it != merchant.cargo.end(); ++it)
            if (cheapest == merchant.cargo.end() ||
                c_.map.registry.commodity(it->first).base_price <
                    c_.map.registry.commodity(cheapest->first).base_price)
                cheapest = it;
        const int dropped = std::min(excess, cheapest->second);
        cheapest->second -= dropped;
        excess -= dropped;
        if (cheapest->second <= 0) merchant.cargo.erase(cheapest);
    }
}

void MerchantTrade::finish(Merchant& merchant) {
    take_back(merchant);
    merchant.orders.pop_front();
}

void MerchantTrade::clear_orders(Merchant& merchant, bool staying) {
    take_back(merchant, staying);
    merchant.orders.clear();
    merchant.via.clear();
    merchant.route.clear();
    halt(merchant);
}

void MerchantTrade::abandon(Merchant& merchant, const MarketRef& target) {
    c_.events.push_back({TradeEvent::Kind::Abandoned,
                         static_cast<int>(&merchant - c_.merchants.data()),
                         market_name(c_.map.world, c_.map.registry, c_.economy, target),
                         merchant.route});
    clear_orders(merchant);
}

bool MerchantTrade::go_on(Merchant& merchant, const MarketRef& target) {
    // Past the places it has got to.
    while (!merchant.via.empty()) {
        const Hop& hop = merchant.via.front();
        const Market* here = market_of(c_.economy, merchant);
        const bool there =
            hop.market ? here && MarketRef{here->region, here->x, here->y} == *hop.market
                       : merchant.inside && merchant.inside->signpost == hop.signpost;
        if (!there) break;
        merchant.via.pop_front();
    }
    const Hop next = merchant.via.empty() ? Hop{target, {}} : merchant.via.front();

    if (const Market* here = market_of(c_.economy, merchant)) {
        const std::string pick = pick_transporter(c_.map, c_.economy, c_.knows, *here, next,
                                                  next.market ? *next.market : target);
        if (!pick.empty() && pick != merchant.transporter) trade_in(merchant, *here, pick);
    }

    const world::Network network = network_of(c_.map, merchant.transporter);
    int region = 0;
    world::Tile tile;
    const world::PlacedBuilding* place = nullptr;
    if (next.market) {
        place = stopping_place(c_.map, c_.economy, *next.market, merchant.transporter);
        if (!place) return false;
        region = next.market->region;
        tile = standing_tile(c_.map.world.region(region), network, *place);
    } else {
        const auto sign = c_.map.world.find_signpost(next.signpost);
        if (!sign) return false;
        region = sign->region;
        tile = world::tile_of(sign->point->x, sign->point->y);
    }
    if (merchant.region == region && merchant.tile == tile) {
        merchant.inside = place ? Stay{place->x, place->y, place->width, place->height, {}}
                                : Stay{tile.x, tile.y, 1, 1, next.signpost};
        return true;
    }
    if (!can_travel(c_.map, network, merchant.region, merchant.tile, region, tile))
        return false;
    send_to(merchant, region, tile);
    return true;
}

void MerchantTrade::follow_orders(Merchant& merchant) {
    for (bool refilled = false;;) {
        if (merchant.orders.empty()) {
            // Round again, as the route now reads.
            if (merchant.route.empty() || refilled) return;
            refilled = true;
            const auto route =
                std::find_if(c_.routes.begin(), c_.routes.end(),
                             [&](const Route& r) { return r.name == merchant.route; });
            if (route == c_.routes.end()) {
                merchant.route.clear();
                return;
            }
            for (const Stop& stop : route->stops) merchant.orders.push_back({stop});
            continue;
        }
        Order& order = merchant.orders.front();
        const MarketRef& target = *order.stop.market;
        const Market* here = market_of(c_.economy, merchant);
        if (here && here->region == target.region && here->x == target.x &&
            here->y == target.y) {
            merchant.via.clear();
            if (!order.active || !complete(merchant, order)) return;
            finish(merchant);
            continue;
        }
        order.active = false;
        if (merchant.destination || !merchant.crossing.empty()) return;
        if (!merchant.via.empty()) {
            if (!go_on(merchant, target)) abandon(merchant, target);
            return;
        }

        const world::PlacedBuilding* place =
            stopping_place(c_.map, c_.economy, target, merchant.transporter);
        const world::Network network = network_of(c_.map, merchant.transporter);
        std::optional<world::Tile> tile;
        if (place)
            tile = standing_tile(c_.map.world.region(target.region), network, *place);
        if (tile && merchant.region == target.region && merchant.tile == *tile) {
            merchant.inside = Stay{place->x, place->y, place->width, place->height, {}};
            return;
        }
        if (!tile || !can_travel(c_.map, network, merchant.region, merchant.tile,
                                 target.region, *tile)) {
            // Round by the depots, if there is a way.
            auto hops = find_depot_route(c_.map, c_.economy, merchant, target);
            if (hops) merchant.via = std::move(*hops);
            if (!hops || !go_on(merchant, target)) abandon(merchant, target);
            return;
        }
        send_to(merchant, target.region, *tile);
        return;
    }
}

}  // namespace opente::sim
