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

/// Looks, after a merchant has been paid, whether it is due another ability.
/// If only one is left to learn it is gained at once. Otherwise two are drawn:
/// the player's merchant waits with them in `offer`, any other takes the better.
/// Returns the ability gained at once by the player's merchant, or -1.
/// `whatever_earned` passes over the test of its earnings.
int consider_ability(Merchant& merchant, const data::DataRegistry& registry,
                     const data::Episode& episode, bool players, Random& random,
                     bool whatever_earned = false);

}  // namespace opente::sim
