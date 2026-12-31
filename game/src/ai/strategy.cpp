#include "ai/strategy.h"

namespace opente::ai {

// Not written yet: a Modern family does nothing.
std::optional<sim::command::Action> decide(const Situation&, const Occasion&) {
    return std::nullopt;
}

}  // namespace opente::ai
