#include "ai/survey.h"

#include "ai/reckon.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <set>

#include "data/building_id.h"
#include "sim/travel.h"

namespace opente::ai {

double output_rate(const sim::PlayerView& view, const sim::Market& market,
                   const std::string& good) {
    const auto entry = view.episode().commodities.find(good);
    if (entry == view.episode().commodities.end() || entry->second.rate <= 0) return 0;
    const int base = view.registry().commodity(good).base_price;
    const double ticks = static_cast<double>(base) /
                         std::max(price_of(view, market, good), 1) * entry->second.rate;
    return 1.0 / std::max(ticks, 1.0);
}

void Survey::update(const sim::PlayerView& view) {
    markets_.clear();
    const std::vector<float>& levels = view.registry().economy().demand_levels;
    for (const sim::Market& market : view.markets()) {
        MarketInfo info;
        info.ref = market.ref();
        const world::Region& region = view.world().region(market.region);
        for (const sim::Member& member : market.members) {
            for (const sim::Line& line : member.lines) {
                if (!line.on || !market.goods.count(line.commodity)) continue;
                const double rate = line.duration > 0
                                        ? 1.0 / line.duration
                                        : output_rate(view, market, line.commodity);
                info.goods[line.commodity].made += rate;
                for (const data::RecipeInput& input :
                     view.episode().commodities.at(line.commodity).inputs)
                    info.goods[input.commodity].input += input.amount * rate;
            }
            const world::PlacedBuilding* placed =
                region.building_with_corner(member.x, member.y);
            if (!placed) continue;
            for (const sim::DemandRow& row : view.demand_rows(market.region, *placed)) {
                if (levels.empty()) break;
                const auto level = std::min<std::size_t>(
                    static_cast<std::size_t>(std::max(row.level, 1)), levels.size());
                info.goods[row.commodity].asked += levels[level - 1];
            }
        }
        markets_.push_back(std::move(info));
    }
}

const MarketInfo* Survey::find(const sim::MarketRef& market) const {
    for (const MarketInfo& info : markets_)
        if (info.ref == market) return &info;
    return nullptr;
}

bool knows(const sim::PlayerView& view, const std::string& transporter) {
    const auto* stats = view.registry().transporter_stats(transporter, view.episode_id());
    if (!stats) return false;
    if (stats->tech.empty()) return true;
    const std::string tech = view.episode_id() + "." + stats->tech;
    return view.technologies().count(tech) &&
           sim::usable(view.advances().standing(tech, view.family()));
}

int speed_of(const data::TransporterEpisodeStats& stats) {
    const data::TransporterSpeed& s = stats.speed;
    const std::string& path = stats.path_type;
    const int own = path == "road"   ? s.road
                    : path == "trai" ? s.trai
                    : path == "rail" ? s.rail
                    : path == "cana" ? s.cana
                    : path == "deep" ? s.deep
                    : path == "dese" ? s.dese
                                     : s.none;
    return own > 0 ? own : std::max({s.none, s.trai, s.road, s.rail, s.cana, s.deep});
}

std::string starting_transporter(const sim::PlayerView& view) {
    std::string found;
    int cheapest = 0;
    for (const auto& [id, type] : view.registry().transporters()) {
        const data::TransporterEpisodeStats* stats = type.in_episode(view.episode_id());
        if (!stats || stats->path_type != "none") continue;
        if (found.empty() || stats->cost < cheapest) {
            found = id;
            cheapest = stats->cost;
        }
    }
    return found;
}

world::Tile tile_of(const sim::MarketRef& market) { return {market.x, market.y}; }

double travel_ticks(const sim::PlayerView& view, int from_region, world::Tile from,
                    int to_region, world::Tile to, int speed, double* risk) {
    const double pace = std::max(speed, 1) * sim::kTilesPerTickPerSpeed;
    if (risk) *risk = 0;
    if (from_region == to_region) return sim::distance_between(from, to) / pace;

    // The fewest crossings, and of those the first found.
    struct At {
        int region;
        world::Tile tile;
        double ticks;
        double peril;
    };
    std::deque<At> frontier{{from_region, from, 0, 0}};
    std::set<std::string> seen;
    while (!frontier.empty()) {
        const At at = frontier.front();
        frontier.pop_front();
        for (const world::SpecialPoint& point :
             view.world().region(at.region).special_points()) {
            const auto sign = view.episode().signs.find(point.id);
            if (sign == view.episode().signs.end() || !seen.insert(point.id).second) continue;
            const auto mate = view.world().find_signpost(sign->second.mate);
            if (!mate) continue;
            seen.insert(sign->second.mate);
            const world::Tile here = world::tile_of(point.x, point.y);
            const At next{mate->region, world::tile_of(mate->point->x, mate->point->y),
                          at.ticks + sim::distance_between(at.tile, here) / pace +
                              sign->second.distance,
                          at.peril + sign->second.peril};
            if (next.region == to_region) {
                if (risk) *risk = next.peril;
                return next.ticks + sim::distance_between(next.tile, to) / pace;
            }
            frontier.push_back(next);
        }
    }
    return 1e9;  // no way there
}

}  // namespace opente::ai
