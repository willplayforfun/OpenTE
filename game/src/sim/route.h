#pragma once

// A family's routes: named lists of stops that its merchants follow round and
// round. No SDL.

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace opente::sim {

/// Which market: the tile of its own building.
struct MarketRef {
    int region = 0;  // index in the world
    int x = 0;
    int y = 0;
    bool operator==(const MarketRef& o) const {
        return region == o.region && x == o.x && y == o.y;
    }
    bool operator!=(const MarketRef& o) const { return !(*this == o); }
};

/// What a merchant does at one market.
struct Stop {
    std::optional<MarketRef> market;    // unset until picked
    std::string transporter;            // to depart on
    std::map<std::string, int> cargo;   // units of each good to depart with
    std::map<std::string, int> guards;  // guards of each kind to depart with
    bool operator==(const Stop& o) const {
        return market == o.market && transporter == o.transporter && cargo == o.cargo &&
               guards == o.guards;
    }
};

struct Route {
    std::string name;
    std::vector<Stop> stops;
    bool operator==(const Route& o) const { return name == o.name && stops == o.stops; }
};

/// A stop a merchant has been told to carry out.
struct Order {
    Stop stop;
    bool active = false;  // the merchant is in the market and being served
    int waited = 0;       // ticks so since the last complaint
};

}  // namespace opente::sim
