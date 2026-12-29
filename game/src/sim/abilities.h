#pragma once

// Merchants learning from trade: when one has earned enough over its life it
// gains another ability, of its family's choosing. See spec/entities.md
// "Merchants". No SDL.

#include "data/registry.h"
#include "sim/merchant.h"
#include "sim/random.h"

namespace opente::sim {

/// The most abilities a merchant can have, the one it was hired with included.
inline constexpr int kMostAbilities = 4;

/// The bonus an ability brings a merchant; 0 if it does not have it.
int ability_bonus(const data::DataRegistry& registry, const Merchant& merchant, int ability);

/// Whether a merchant has earned enough for another ability.
bool ability_due(const Merchant& merchant, const data::Episode& episode);

/// What came of teaching a merchant.
struct Teaching {
    enum class Result {
        Nothing,  // it can learn no more, or has yet to choose from its last offer
        Offered,  // two abilities wait in its `offer`
        Learned,  // it has gained `ability`
    };
    Result result = Result::Nothing;
    int ability = -1;
};

/// Teaches a merchant, whatever it has earned. If only one ability is left to
/// learn, it is gained at once. Otherwise two are drawn: the merchant waits with
/// them if `family_picks`, and else takes the better.
Teaching teach(Merchant& merchant, const data::DataRegistry& registry,
               const data::Episode& episode, bool family_picks, Random& random);

}  // namespace opente::sim
