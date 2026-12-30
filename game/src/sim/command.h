#pragma once

// Everything a family can do in a game, one value per action. A command is
// handed to `GameSession::apply`, which checks it, applies it and says what came
// of it. Human screens and computer families use the same ones. Merchants are
// told by their place in the list of merchants. No SDL.

#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "sim/encounter_types.h"
#include "sim/market_types.h"
#include "sim/outcome.h"
#include "sim/route.h"
#include "world/region.h"

namespace opente::sim {

namespace command {

/// Hires one of the merchants on offer.
struct Hire {
    int candidate = -1;  // place in the episode's list of merchants
};
/// Sends a merchant to a tile.
struct MoveMerchant {
    int merchant = 0;
    int region = 0;
    int x = 0;
    int y = 0;
};
/// Saves a route over the one of its own name, or else as a new one.
struct SaveRoute {
    Route route;
    std::string replacing;  // the name it was opened under; empty for a new one
};
struct DeleteRoute {
    std::string name;
};
/// Sends a merchant round a route.
struct Embark {
    int merchant = 0;
    std::string route;
};
struct ClearOrders {
    int merchant = 0;
};
struct ResetEarnings {
    int merchant = 0;
};
/// Throws away one unit a merchant carries or has up for sale.
struct DropCargo {
    int merchant = 0;
    std::string good;
    bool on_offer = false;
};
/// Puts up a building with its top tile at `(x, y)`.
struct Build {
    int region = 0;
    std::string building;  // key into the buildings table
    int x = 0;
    int y = 0;
};
/// Lays a path through the points, in the order they were asked for.
struct LayPath {
    int region = 0;
    std::string path_type;
    std::vector<world::Tile> points;
};
struct UpgradeMarket {
    int region = 0;
    int x = 0;
    int y = 0;
};
struct BuyWorkshop {
    int region = 0;
    int x = 0;
    int y = 0;
};
struct SetLine {
    int region = 0;
    int x = 0;
    int y = 0;
    std::string commodity;
    LineMode mode = LineMode::Auto;
};
/// Buys or licenses an advance.
struct BuyAdvance {
    std::string id;
};
/// Offers an advance the family has alone to the others.
struct OfferAdvance {
    std::string id;
};
/// Gives a merchant one of the two abilities it was offered.
struct ChooseAbility {
    int merchant = 0;
    int ability = 0;
};
/// Answers the family's first pending bandit encounter.
struct AnswerEncounter {
    CombatChoice choice = CombatChoice::Fight;
};

using Action = std::variant<Hire, MoveMerchant, SaveRoute, DeleteRoute, Embark, ClearOrders,
                            ResetEarnings, DropCargo, Build, LayPath, UpgradeMarket,
                            BuyWorkshop, SetLine, BuyAdvance, OfferAdvance, ChooseAbility,
                            AnswerEncounter>;

}  // namespace command

struct Command {
    int family = 0;  // the `play` record number of who asks
    command::Action action;
};

/// What came of trying to hire a merchant.
enum class Hiring {
    Hired,
    NotOnOffer,  // no candidate picked, or not one of those on offer
    TooDear,
    NoRoom,      // nowhere to stand beside the headquarters
};

/// What came of a command.
struct Result {
    Outcome outcome = Outcome::ignored();
    Hiring hiring = Hiring::NotOnOffer;  // of `command::Hire`
    int merchant = -1;                   // the one hired
    std::optional<CombatReport> report;  // of `command::AnswerEncounter`

    bool done() const { return outcome.is_done(); }
    /// The code of why it was refused; null if it was not.
    const char* refusal() const { return outcome.refusal(); }
};

/// The next tier a market can be raised to.
struct Upgrade {
    std::string tier;      // "mark", "baza" or "empo"
    std::string building;  // key into the buildings table
    int price = 0;         // the difference in building costs
};

}  // namespace opente::sim
