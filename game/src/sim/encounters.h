#pragma once

// Merchants meeting bandits: how strong the bandits at each signpost are, who
// has run into them, and what comes of the player's answer. sim/combat.h has the
// rules of the fight and the odds; GameSession applies what is decided here. See
// spec/simulation.md "Bandit encounters". No SDL.

#include <deque>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "data/registry.h"
#include "sim/combat.h"
#include "sim/economy.h"
#include "sim/events.h"
#include "sim/merchant.h"
#include "sim/random.h"
#include "sim/travel.h"

namespace opente::sim {

/// Bandits a merchant has run into, until the player has said what to do.
struct PendingEncounter {
    int merchant = 0;                  // place in the list of merchants
    std::string signpost;              // the one it was leaving by
    std::vector<std::string> bandits;  // the type of each, ids into the bandits table
};

/// What the player is shown of the pending encounter.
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

/// An encounter answered: what to tell the player, and what to do to the
/// merchant.
struct EncounterResult {
    CombatReport report;
    int merchant = 0;
    std::vector<bool> guard_fell;  // by place in its guards; empty without a fight
    bool abandoned = false;        // it got away by leaving everything behind
    bool captured = false;
};

/// How a signpost's bandits are described: `comb.qual` keys.
struct BanditOutlook {
    const char* presence = "";  // how often they are met
    const char* force = "";     // how strong they are
};

/// What the encounters read. All of it belongs to the game.
struct EncounterContext {
    TravelMap map;
    const Economy& economy;
    const Events& events;
    const std::vector<Merchant>& merchants;
    int money = 0;   // the human family's
    int ransom = 0;  // what the capture of one of its merchants costs
};

class Encounters {
public:
    Encounters() = default;
    /// Every signpost of the episode at its usual force. `registry` must outlive
    /// this.
    Encounters(const data::DataRegistry& registry, const std::string& episode_id);

    /// Every so often, moves each signpost's force a step back towards what it is
    /// when left alone.
    void recover(const world::World& world, const Events& events, long long now);
    /// A merchant sets out from the signpost it is at: bandits may be waiting.
    void set_out(const EncounterContext& context, int merchant, Random& random);
    /// Brings bandits upon a merchant wherever it is, whatever the chances. False
    /// if none can be raised.
    bool ambush(const EncounterContext& context, int merchant, Random& random);

    bool pending() const { return !pending_.empty(); }
    /// The first pending encounter.
    std::optional<EncounterView> current(const EncounterContext& context) const;
    /// Answers it. Nothing if there is none, or the choice is not open.
    std::optional<EncounterResult> resolve(const EncounterContext& context,
                                           CombatChoice choice, Random& random);

    BanditOutlook outlook(const Events& events, int region, const std::string& signpost) const;

private:
    friend struct SaveCodec;

    /// Puts together a party at a signpost to meet a merchant.
    bool raise_party(const EncounterContext& context, int merchant,
                     const std::string& signpost, Random& random);
    /// What capturing a merchant costs its family.
    int ransom_of(const EncounterContext& context, const Merchant& merchant) const;
    std::vector<combat::Fighter> guard_party(const Merchant& merchant) const;
    std::vector<combat::Fighter> bandit_party(const std::vector<std::string>& types) const;
    /// Fights the encounter out, filling in its result. True if the guards won.
    bool fight(const EncounterContext& context, const PendingEncounter& encounter,
               Random& random, EncounterResult& result);
    /// The bandits at a signpost grow stronger on what they took from a merchant.
    void enrich(const EncounterContext& context, const std::string& signpost,
                const Merchant& merchant, int ransom);

    const data::DataRegistry* registry_ = nullptr;
    const data::Episode* episode_ = nullptr;
    std::map<std::string, int> force_;      // by signpost id
    std::deque<PendingEncounter> pending_;  // first to be answered first
};

}  // namespace opente::sim
