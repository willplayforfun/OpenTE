#pragma once

// What a family is told of the bandits one of its merchants has met, what it can
// answer and what came of it. No SDL.

#include <string>
#include <vector>

#include "sim/combat.h"

namespace opente::sim {

/// What a family is shown of its pending encounter.
struct EncounterView {
    int merchant = 0;
    std::string signpost;
    std::string signpost_name;
    std::string from_region;  // names of the regions the signpost links
    std::string to_region;
    combat::Group group;
    std::vector<std::string> bandits;
    int bribe = 0;
    int fight_odds = 0;
    int parley_odds = 0;
    int flee_odds = 0;
    int abandon_odds = 0;
    bool can_parley = false;   // the family can pay the bribe
    bool can_abandon = false;  // there is cargo, and it is not at sea
};

enum class CombatChoice { Fight, Parley, Flee, Abandon };

enum class CombatOutcome {
    Won,
    Lost,
    Bribed,
    RefusedWon,   // the bribe was refused and the guards won
    RefusedLost,  // the bribe was refused and the guards lost
    GotAway,
    Caught,
};

struct CombatReport {
    CombatOutcome outcome = CombatOutcome::GotAway;
    std::string merchant;  // name
    std::string bandits;   // the type the party is called after
    int coins = 0;         // won from the bandits
    int bribe = 0;         // paid to them
    int ransom = 0;        // what capture costs, whether or not it came to that
};

}  // namespace opente::sim
