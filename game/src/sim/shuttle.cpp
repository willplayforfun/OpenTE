#include "sim/shuttle.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <queue>
#include <vector>

#include "data/building_id.h"
#include "sim/trading.h"

namespace opente::sim {

namespace {

using world::Network;

constexpr Network kNetworks[] = {Network::Ground, Network::Trail, Network::Road,
                                 Network::Rail,   Network::Canal, Network::Deep};

/// A market or a signpost.
struct Place {
    int region = 0;
    Hop hop;
    world::Tile tile;  // where distances are measured from
};

/// The building of a market a traveller on `network` comes and goes by: a depot
/// that takes it in, or the market itself for those off every network.
const world::PlacedBuilding* entrance(const TravelMap& map, const Market& market,
                                      Network network) {
    const world::Region& region = map.world.region(market.region);
    for (const Member& member : market.members) {
        const data::Building& type = map.registry.building(member.id);
        if (type.type == "bdep" && data::building_tag(member.id) != "head" &&
            world::accepts(type.category, network))
            return region.building_with_corner(member.x, member.y);
    }
    return network == Network::Ground ? region.building_with_corner(market.x, market.y)
                                      : nullptr;
}

/// The tile a traveller on `network` stands on at a place; nothing if the place
/// does not take it in.
std::optional<world::Tile> tile_at(const TravelMap& map, const Economy& economy,
                                   const Place& place, Network network) {
    const world::Region& region = map.world.region(place.region);
    if (!place.hop.market) {
        const world::SpecialPoint* sign = region.signpost_at(place.tile.x, place.tile.y);
        if (!sign || !world::accepts(signpost_category(map, *sign), network))
            return std::nullopt;
        return place.tile;
    }
    const Market* market = economy.market_hub(place.region, place.tile.x, place.tile.y);
    if (!market) return std::nullopt;
    const world::PlacedBuilding* building = entrance(map, *market, network);
    if (!building) return std::nullopt;
    return standing_tile(region, network, *building);
}

/// Whether a market has a depot, and so is somewhere to change at.
bool has_any_depot(const TravelMap& map, const Market& market) {
    return std::any_of(market.members.begin(), market.members.end(), [&](const Member& m) {
        return map.registry.building(m.id).type == "bdep" &&
               data::building_tag(m.id) != "head";
    });
}

Place place_of(const MarketRef& market) {
    return {market.region, Hop{market, {}}, {market.x, market.y}};
}

std::optional<Place> signpost_place(const TravelMap& map, const std::string& id) {
    const auto found = map.world.find_signpost(id);
    if (!found) return std::nullopt;
    return Place{found->region, Hop{std::nullopt, id},
                 world::tile_of(found->point->x, found->point->y)};
}

/// How far apart two tiles are, going straight and diagonally.
double distance_between(world::Tile a, world::Tile b) {
    const int dx = std::abs(a.x - b.x), dy = std::abs(a.y - b.y);
    return std::max(dx, dy) + 0.414 * std::min(dx, dy);
}

}  // namespace

std::optional<std::deque<Hop>> find_depot_route(const TravelMap& map, const Economy& economy,
                                                const Merchant& merchant,
                                                const MarketRef& target) {
    const auto& signs = map.registry.episode(map.episode).signs;

    // Every place that can be passed through, the target and the start.
    std::vector<Place> places{place_of(target)};
    for (const Market& market : economy.markets()) {
        const MarketRef ref{market.region, market.x, market.y};
        if (ref != target && has_any_depot(map, market)) places.push_back(place_of(ref));
    }
    for (int r = 0; r < map.world.region_count(); ++r)
        for (const world::SpecialPoint& point : map.world.region(r).special_points())
            if (signs.count(point.id))
                if (const auto place = signpost_place(map, point.id)) places.push_back(*place);

    const Market* inside = market_of(economy, merchant);
    Place start{merchant.region, {}, merchant.tile};
    if (inside)
        start = place_of({inside->region, inside->x, inside->y});
    else if (merchant.inside && !merchant.inside->signpost.empty())
        start = *signpost_place(map, merchant.inside->signpost);
    const bool on_the_road = !inside && start.hop.signpost.empty();

    std::size_t from = places.size();
    for (std::size_t i = 0; i < places.size(); ++i)
        if (!on_the_road && places[i].hop == start.hop) from = i;
    if (from == places.size()) places.push_back(start);

    std::map<std::pair<std::size_t, Network>, std::optional<world::Tile>> tiles;
    const auto tile_of_place = [&](std::size_t i, Network network) {
        const auto key = std::make_pair(i, network);
        const auto found = tiles.find(key);
        if (found != tiles.end()) return found->second;
        return tiles.emplace(key, tile_at(map, economy, places[i], network)).first->second;
    };

    std::vector<double> distance(places.size(), -1);
    std::vector<std::size_t> before(places.size(), from);
    std::vector<bool> done(places.size(), false);
    using Entry = std::pair<double, std::size_t>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
    distance[from] = 0;
    open.push({0, from});
    const auto offer = [&](std::size_t u, std::size_t v, double length) {
        const double total = distance[u] + length;
        if (done[v] || (distance[v] >= 0 && distance[v] <= total)) return;
        distance[v] = total;
        before[v] = u;
        open.push({total, v});
    };

    while (!open.empty()) {
        const std::size_t u = open.top().second;
        open.pop();
        if (done[u]) continue;
        done[u] = true;
        if (u == 0) break;  // the target
        const Place& at = places[u];

        for (const Network network : kNetworks) {
            // Away from any place it has only what it is travelling on.
            if (u == from && on_the_road && network != network_of(map, merchant.transporter))
                continue;
            const std::optional<world::Tile> tile =
                u == from && on_the_road ? merchant.tile : tile_of_place(u, network);
            if (!tile) continue;

            std::vector<std::size_t> near;
            std::vector<world::Tile> goals;
            for (std::size_t v = 0; v < places.size(); ++v) {
                if (done[v] || v == from || places[v].region != at.region) continue;
                if (const auto goal = tile_of_place(v, network)) {
                    near.push_back(v);
                    goals.push_back(*goal);
                }
            }
            const std::vector<bool> reached =
                world::reached(map.world.region(at.region), network, *tile, goals);
            for (std::size_t i = 0; i < near.size(); ++i)
                if (reached[i]) offer(u, near[i], distance_between(at.tile, places[near[i]].tile));
        }

        // Through a signpost to its mate.
        if (!at.hop.signpost.empty()) {
            const data::Signpost& sign = signs.at(at.hop.signpost);
            for (std::size_t v = 0; v < places.size(); ++v)
                if (places[v].hop.signpost == sign.mate) offer(u, v, sign.distance);
        }
    }

    if (!done[0]) return std::nullopt;
    std::deque<Hop> hops;
    for (std::size_t i = before[0]; i != from; i = before[i]) hops.push_front(places[i].hop);
    return hops;
}

std::string pick_transporter(const TravelMap& map, const Economy& economy,
                             const std::function<bool(const data::Transporter&)>& knows,
                             const Market& here, const Hop& next,
                             const MarketRef& depot_market) {
    const Place start = place_of({here.region, here.x, here.y});
    Place end;
    if (next.market) {
        end = place_of(*next.market);
    } else {
        const auto sign = signpost_place(map, next.signpost);
        if (!sign) return {};
        end = *sign;
    }
    const Market* depots =
        economy.market_hub(depot_market.region, depot_market.x, depot_market.y);
    if (!depots) return {};

    struct Kind {
        Network network;
        const char* path;
        int data::TransporterSpeed::*speed;
    };
    static const Kind kBestFirst[] = {
        {Network::Rail, "rail", &data::TransporterSpeed::rail},
        {Network::Deep, "deep", &data::TransporterSpeed::deep},
        {Network::Canal, "cana", &data::TransporterSpeed::cana},
        {Network::Road, "road", &data::TransporterSpeed::road},
        {Network::Trail, "trai", &data::TransporterSpeed::trai},
        {Network::Ground, "none", &data::TransporterSpeed::none},
    };
    for (const Kind& kind : kBestFirst) {
        const auto a = tile_at(map, economy, start, kind.network);
        const auto b = tile_at(map, economy, end, kind.network);
        if (!a || !b || !can_travel(map, kind.network, start.region, *a, end.region, *b))
            continue;

        std::string best;
        int fastest = 0;
        for (const auto& [id, type] : map.registry.transporters()) {
            const data::TransporterEpisodeStats* stats = type.in_episode(map.episode);
            if (!stats) continue;
            // What travels on less can use a road or a trail too.
            const std::string& path = stats->path_type;
            const bool fits =
                path == kind.path ||
                (kind.network == Network::Road && (path == "trai" || path == "none")) ||
                (kind.network == Network::Trail && path == "none");
            if (!fits || !knows(type) ||
                !has_depot(map.registry, map.episode, *depots, id))
                continue;
            if (stats->speed.*kind.speed > fastest) {
                fastest = stats->speed.*kind.speed;
                best = id;
            }
        }
        return best;
    }
    return {};
}

}  // namespace opente::sim
