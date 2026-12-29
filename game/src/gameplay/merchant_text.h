#pragma once

#include <string>

#include "data/registry.h"
#include "sim/game_session.h"

namespace opente::gameplay {

/// The name of the merchant's route, or that they have none.
std::string merchant_route(const data::DataRegistry& registry, const sim::Merchant& merchant);

/// What the merchant is doing: heading for a market, on the go, stopped at the
/// place they are inside, or idle.
std::string merchant_action(const data::DataRegistry& registry, const sim::GameSession& session,
                            const sim::Merchant& merchant);

/// What the bottom bar says of a merchant under the pointer, as two lines: name
/// and family, then route and action. Another family's merchant gives only the
/// action.
std::string merchant_hint(const data::DataRegistry& registry, const sim::GameSession& session,
                          const sim::Merchant& merchant);

/// The message that tells the family what has happened to its merchant; empty if
/// it is not told in words.
std::string trade_event_message(const data::DataRegistry& registry,
                                const sim::Merchant& merchant, const sim::TradeEvent& event);

}  // namespace opente::gameplay
