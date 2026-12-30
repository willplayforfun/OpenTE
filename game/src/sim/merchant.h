#pragma once

// A family's merchants. No SDL; see gameplay/ for how they are shown.

#include <algorithm>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "sim/random.h"
#include "sim/route.h"
#include "world/region.h"
#include "world/travel.h"

namespace opente::sim {

/// Where a merchant has been told to go.
struct Destination {
    int region = 0;  // index in the world
    world::Tile tile;
};

/// A place to call at on the way round by depots: a market, or a signpost.
struct Hop {
    std::optional<MarketRef> market;
    std::string signpost;  // if it is not a market
    bool operator==(const Hop& o) const {
        return market == o.market && signpost == o.signpost;
    }
};

/// The place a merchant is inside: its footprint, and the signpost's id if it
/// is one.
struct Stay {
    int x = 0;
    int y = 0;
    int width = 1;
    int height = 1;
    std::string signpost;
};

/// The abilities by their place in the abilities table.
enum AbilityIndex : int {
    kPathfinding,
    kSeamanship,
    kAnimalHusbandry,
    kPioneering,
    kRiverPilot,
    kMilitaryKickbacks,
    kFamineRelief,
    kPriceGouging,
    kMarketeering,
    kHonestReputation,
    kLeadership,
    kPersuasion,
    kEscapeArtist,
};

struct Merchant {
    bool has_ability(int ability) const { return (abilities & (1u << ability)) != 0; }
    void learn(int ability) { abilities |= 1u << ability; }
    /// The indices of the abilities it has, lowest first.
    std::vector<int> held_abilities() const;
    /// Counts coins it has gained, or spent if negative.
    void earn(int coins) {
        earnings += coins;
        lifetime_earnings += coins;
    }

    std::string name;
    int owner = 0;              // the family's `play` record number
    int roster_index = 0;       // place in the episode's list of merchants
    std::string transporter;    // key into the transporters table
    std::uint32_t abilities = 0;  // one bit per ability index
    std::string route;            // the route it follows; empty for none
    std::deque<Order> orders;     // what is left of this lap, next first
    std::deque<Hop> via;          // to call at before the next order's market
    std::map<std::string, int> cargo;   // goods carried, not counting those on offer
    /// Where the units in `cargo` were made (region indices), latest bought
    /// last. Units are lost and sold latest first. `cargo` is what counts: a
    /// list may run long after a loss, until it is next used.
    std::map<std::string, std::deque<int>> origins;
    /// Takes on a unit made in region `origin`.
    void load_unit(const std::string& good, int origin) {
        line_up_origins(good);
        origins[good].push_back(origin);
        ++cargo[good];
    }
    /// Where the latest unit of a good was made, which is taken off `origins`;
    /// the caller takes it out of `cargo`.
    int take_origin(const std::string& good) {
        line_up_origins(good);
        std::deque<int>& list = origins[good];
        if (list.empty()) return region;
        const int origin = list.back();
        list.pop_back();
        return origin;
    }
    /// Makes a good's list as long as the number carried, taking units nothing
    /// is known of to be from where the merchant is, and the oldest.
    void line_up_origins(const std::string& good) {
        const auto found = cargo.find(good);
        const std::size_t count =
            found == cargo.end() ? 0 : static_cast<std::size_t>(std::max(found->second, 0));
        std::deque<int>& list = origins[good];
        if (list.size() > count) list.resize(count);
        while (list.size() < count) list.push_front(region);
    }
    std::vector<std::string> guards;    // the kind of each guard, longest with it first
    int earnings = 0;             // gained less spent since last reset
    int lifetime_earnings = 0;    // the same since it was hired
    std::vector<int> offer;       // two abilities to choose between, if any
    int region = 0;             // index in the world
    double x = 0;               // map position in tiles
    double y = 0;
    int direction = 0;          // 0 = north-west, then clockwise to 7 = west
    int frame = 0;              // movement steps taken; the walk cycle wraps it

    world::Tile tile;            // the one it is on
    std::optional<Stay> inside;  // while in a place it is not on view
    std::optional<Destination> destination;
    std::string crossing;        // the signpost it is leaving the region by
    int crossing_ticks = -1;     // left on the way; -1 before it sets out

    std::vector<world::Point> path;  // the points still to head for
    std::size_t next_point = 0;
    int speed = 0;          // 0..100, on the tile it last entered
    double step_x = 0;      // each movement step towards the next point
    double step_y = 0;
    int steps_left = 0;
};

/// A tile beside `building` for a merchant of `region_index` to stand on, drawn
/// at random from the best kind available: clear ground, else ground with a
/// decoration or merchant on it, else another building's. Nothing if no tile
/// round the building will do.
std::optional<world::Tile> tile_beside(const world::Region& region, int region_index,
                                   const world::PlacedBuilding& building,
                                   const std::vector<Merchant>& merchants,
                                   Random& random);

}  // namespace opente::sim
