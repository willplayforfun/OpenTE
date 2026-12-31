#pragma once

// What a Modern family decides. Its controller (ai_controller_modern.cpp) notices
// when there is something to decide and holds the family to its reaction time
// and actions a minute; this is where the choice is made. No SDL.

#include <functional>
#include <optional>

#include <nlohmann/json.hpp>

#include "sim/command.h"
#include "sim/player_view.h"
#include "sim/random.h"

namespace opente::ai {

/// Something there is to decide.
struct Occasion {
    enum class Kind {
        Family,     // nothing is pressing: whatever it would do next
        Merchant,   // `merchant` stands idle
        Encounter,  // bandits have one of its merchants
        Ability,    // `merchant` has two abilities to choose between
    };
    Kind kind = Kind::Family;
    int merchant = -1;
    bool operator==(const Occasion&) const = default;
};

/// What there is to decide it with.
struct Situation {
    const sim::PlayerView& view;
    /// What came of the command last given on this occasion; null for the first.
    const sim::Result* last = nullptr;
    /// The family's own generator. Draw on no other.
    sim::Random& random;
    /// Whatever the strategy wants to remember. It is saved with the game, and
    /// is the only place to keep anything: a loaded game must decide as the
    /// saved one would have.
    nlohmann::json& notes;
};

/// The next command for an occasion, or nothing if there is nothing to do. It is
/// asked when the family may act, and again after each command for as long as it
/// gives one.
///
/// The idle merchants, encounters and abilities come first, each a reaction time
/// after it is noticed. With none of them waiting it is asked about the family,
/// at most once a tick while it has nothing to give.
using Strategy =
    std::function<std::optional<sim::command::Action>(const Situation&, const Occasion&)>;

/// The Modern family's strategy.
std::optional<sim::command::Action> decide(const Situation& situation, const Occasion& occasion);

}  // namespace opente::ai
