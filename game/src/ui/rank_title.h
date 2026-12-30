#pragma once

#include <string>

#include "data/registry.h"
#include "sim/score.h"

namespace opente::ui {

/// The title a score earns in an episode, "Animal Handler" to "Merchant Prince".
inline std::string rank_title(const data::DataRegistry& registry, const data::Episode& episode,
                              int score) {
    const auto key = [](int rank) { return "high.rank.[" + std::to_string(rank) + "]"; };
    int ranks = 0;
    while (registry.strings().count(key(ranks + 1))) ++ranks;
    return registry.text(key(sim::rank_of(episode, score, ranks)));
}

}  // namespace opente::ui
