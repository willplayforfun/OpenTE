#include "sim/abilities.h"

#include <cstddef>
#include <vector>

namespace opente::sim {

int ability_bonus(const data::DataRegistry& registry, const Merchant& merchant, int ability) {
    return merchant.has_ability(ability) ? registry.ability(ability).bonus : 0;
}

bool ability_due(const Merchant& merchant, const data::Episode& episode) {
    // The first threshold is that of the second ability.
    const std::size_t held = merchant.held_abilities().size();
    const std::size_t step = held > 0 ? held - 1 : 0;
    return step < episode.ability_thresholds.size() &&
           merchant.lifetime_earnings >= episode.ability_thresholds[step];
}

Teaching teach(Merchant& merchant, const data::DataRegistry& registry,
               const data::Episode& episode, bool family_picks, Random& random) {
    using Result = Teaching::Result;
    if (!merchant.offer.empty() || merchant.held_abilities().size() >= kMostAbilities)
        return {};

    std::vector<int> open;
    for (const int ability : episode.abilities)
        if (!merchant.has_ability(ability)) open.push_back(ability);
    if (open.empty()) return {};

    if (open.size() == 1) {
        merchant.learn(open.front());
        return {Result::Learned, open.front()};
    }
    const int first = random.draw(open), second = random.draw(open);
    if (family_picks) {
        merchant.offer = {first, second};
        return {Result::Offered};
    }
    const int better =
        registry.ability(first).rank < registry.ability(second).rank ? first : second;
    merchant.learn(better);
    return {Result::Learned, better};
}

}  // namespace opente::sim
