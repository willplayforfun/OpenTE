#include "sim/abilities.h"

#include <cstddef>
#include <vector>

namespace opente::sim {

int consider_ability(Merchant& merchant, const data::DataRegistry& registry,
                     const data::Episode& episode, bool players, Random& random,
                     bool whatever_earned) {
    if (!merchant.offer.empty()) return -1;  // still waiting for a choice

    int held = 0;
    for (std::uint32_t bits = merchant.abilities; bits; bits >>= 1) held += bits & 1u;
    if (held >= kMostAbilities) return -1;
    // The first threshold is that of the second ability.
    const auto step = static_cast<std::size_t>(held > 0 ? held - 1 : 0);
    if (!whatever_earned && (step >= episode.ability_thresholds.size() ||
                             merchant.lifetime_earnings < episode.ability_thresholds[step]))
        return -1;

    std::vector<int> open;
    for (const int ability : episode.abilities)
        if (!(merchant.abilities & (1u << ability))) open.push_back(ability);
    if (open.empty()) return -1;

    const auto learn = [&](int ability) { merchant.abilities |= 1u << ability; };
    if (open.size() == 1) {
        learn(open.front());
        return players ? open.front() : -1;
    }
    const auto draw = [&] {
        const auto at = open.begin() + static_cast<std::ptrdiff_t>(random() % open.size());
        const int ability = *at;
        open.erase(at);
        return ability;
    };
    const int first = draw(), second = draw();
    if (players)
        merchant.offer = {first, second};
    else
        learn(registry.ability(first).rank < registry.ability(second).rank ? first : second);
    return -1;
}

}  // namespace opente::sim
