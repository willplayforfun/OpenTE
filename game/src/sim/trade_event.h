#pragma once

// What happens to a merchant that its family should hear about. No SDL.

#include <string>

namespace opente::sim {

struct TradeEvent {
    enum class Kind {
        Impatient,  // it has waited a long time at `market`
        Abandoned,  // it gave up `route`: `market` is out of reach
        Spent,      // it paid for a new transporter or a unit of cargo
        Sold,       // it was paid for a unit of cargo
        Captured,   // bandits took it, and it is home again; `route` it was on
        Graduated,  // it has gained `ability`, the only one left for it
    };
    Kind kind = Kind::Spent;
    int merchant = 0;  // place in the list of merchants
    std::string market;
    std::string route;
    int ability = -1;
};

}  // namespace opente::sim
