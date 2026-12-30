#pragma once

// A market as it stands: its buildings and its goods. No SDL.

#include <deque>
#include <map>
#include <string>
#include <vector>

#include "sim/market.h"
#include "sim/route.h"

namespace opente::sim {

/// One good a building makes.
struct Line {
    std::string commodity;
    bool on = false;
    int countdown = 0;  // ticks until the unit in hand is finished
    int duration = 0;   // ticks the unit in hand takes altogether
    std::map<std::string, int> missing;  // inputs still to be bought for it
    /// A workshop's line: it stops and starts by itself as it pays or does not.
    bool automatic = true;
};

/// How a family sets a line of a workshop it owns.
enum class LineMode {
    Active,  // works whether or not it pays
    Auto,    // works while it pays
    Off,
};

/// A building in a market.
struct Member {
    int number = 0;  // tells buildings apart in the queues; from 1
    int x = 0;       // the building's tile
    int y = 0;
    std::string id;  // key into the buildings table
    int owner = 0;   // its family, 0 if none
    int cash = 0;    // what the building has taken less what it has paid
    // Ticks until it next asks for each commodity.
    std::map<std::string, int> countdowns;
    std::vector<Line> lines;  // of a resource building or workshop
    // By input, the lines waiting for a unit of it, next first.
    std::map<std::string, std::deque<std::string>> waiting;
};

struct Market {
    MarketRef ref() const { return {region, x, y}; }

    int region = 0;  // index in the world
    int x = 0;       // the market building's tile
    int y = 0;
    std::string id;  // key into the buildings table
    std::vector<Member> members;
    std::map<std::string, MarketGood> goods;  // by commodity id
    int dwellings = 0;
    int check_in = 0;  // ticks to skip before the next population check
    int founder = 0;   // the family that built it, 0 if none
    long long founded = 0;  // the tick it was built
    /// Units a family has sold here to anyone but itself, since it was built.
    long long trades = 0;
};

/// A good a building asks for, as its window lists it.
struct DemandRow {
    std::string commodity;
    int level = 1;  // how much it asks, 1 and up
};

}  // namespace opente::sim
