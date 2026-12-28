#include "sim/market_names.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace opente::sim {

namespace {

constexpr int kPlainName = -1;

/// The compass forms for a market that lies off a city, best first: 0 (north)
/// to 7, clockwise. North on screen is towards lower x and y.
std::array<int, 2> compass_forms(world::Tile market, world::Tile city) {
    int form = 0;
    if (market.x > city.x) form = market.y > city.y ? 4 : market.y == city.y ? 3 : 2;
    else if (market.x < city.x) form = market.y > city.y ? 6 : market.y == city.y ? 7 : 0;
    else form = market.y > city.y ? 5 : 1;

    // The second choice is the neighbour the market leans towards.
    const int a = (city.x - market.x) - (city.y - market.y);
    const int b = (city.x - market.x) + (city.y - market.y);
    const bool along = std::abs(b) <= std::abs(a);
    const int second[8] = {a >= 0 ? 7 : 1, along ? 2 : 0, b >= 0 ? 1 : 3, along ? 2 : 4,
                           a >= 0 ? 5 : 3, along ? 6 : 4, b >= 0 ? 7 : 5, along ? 6 : 0};
    return {form, second[form]};
}

}  // namespace

MarketNames::MarketNames(const data::DataRegistry& registry) {
    constexpr const char* kDirections[8] = {"nort", "noea", "east", "soea",
                                            "sout", "sowe", "west", "nowe"};
    for (std::size_t i = 0; i < direction_formats_.size(); ++i)
        direction_formats_[i] =
            registry.text(std::string("uist.dirs.") + kDirections[i], "[1]");
}

std::string MarketNames::next(const world::Region& region, const world::PlacedBuilding& market,
                              int city_reach) {
    // Positions are the centres of the footprints; a city's is one tile.
    const world::Point centre{market.x + market.width / 2.0, market.y + market.height / 2.0};

    const std::vector<world::City>& cities = region.cities();
    std::size_t nearest = cities.size();
    double best = 0;
    for (std::size_t i = 0; i < cities.size(); ++i) {
        const double away =
            std::hypot(cities[i].x + 0.5 - centre.x, cities[i].y + 0.5 - centre.y);
        if (nearest == cities.size() || away < best) {
            nearest = i;
            best = away;
        }
    }

    if (nearest < cities.size()) {
        const world::City& city = cities[nearest];
        const auto take = [&](int form) { return taken_.insert({nearest, form}).second; };

        const world::Tile market_tile = world::tile_of(centre.x, centre.y);
        const world::Tile city_tile = world::tile_of(city.x + 0.5, city.y + 0.5);
        const bool within = static_cast<int>(best) <= city_reach || market_tile == city_tile;
        if (within && take(kPlainName)) return city.name;
        if (market_tile != city_tile) {
            for (const int form : compass_forms(market_tile, city_tile)) {
                if (!take(form)) continue;
                std::string name = direction_formats_[static_cast<std::size_t>(form)];
                const std::size_t at = name.find("[1]");
                return at == std::string::npos ? city.name : name.replace(at, 3, city.name);
            }
        }
    }

    if (spare_names_taken_ < region.spare_city_names().size())
        return region.spare_city_names()[spare_names_taken_++];
    const auto markets =
        std::count_if(region.buildings().begin(), region.buildings().end(),
                      [](const world::PlacedBuilding& b) { return b.radius != 0; });
    return "** MARKET " + std::to_string(markets + 1) + " **";
}

}  // namespace opente::sim
