#pragma once

// How new markets get their names.

#include <array>
#include <cstddef>
#include <set>
#include <string>
#include <utility>

#include "data/registry.h"
#include "world/region.h"

namespace opente::sim {

/// Names the markets of one region after its cities. A name, once given, is not
/// given again.
class MarketNames {
public:
    explicit MarketNames(const data::DataRegistry& registry);

    /// The name for `market`, which is about to be built in `region`. In order
    /// of preference: the nearest city's own name, if it is within `city_reach`;
    /// its compass form for where the market lies; a second form next to that
    /// one; the region's next spare name; a number.
    std::string next(const world::Region& region, const world::PlacedBuilding& market,
                     int city_reach);

private:
    friend struct SaveCodec;

    /// The words the compass forms of a city's name are made from, each with a
    /// `[1]` for the city: north first, then clockwise.
    std::array<std::string, 8> direction_formats_;
    /// City and form (-1 its plain name, 0-7 a compass form) already in use.
    std::set<std::pair<std::size_t, int>> taken_;
    std::size_t spare_names_taken_ = 0;
};

}  // namespace opente::sim
