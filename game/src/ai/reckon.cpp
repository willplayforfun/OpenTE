#include "ai/reckon.h"

#include <algorithm>

#include "sim/market.h"

namespace opente::ai {

int price_of(const sim::PlayerView& view, const sim::Market& market, const std::string& good) {
    const auto found = market.goods.find(good);
    return found != market.goods.end() ? static_cast<int>(found->second.price)
                                       : view.registry().commodity(good).base_price;
}

double units_taken(const sim::PlayerView& view, const Flow& flow, const std::string& good,
                   double price) {
    const double base = view.registry().commodity(good).base_price;
    const double dear = std::max(price, 1.0);
    return flow.asked * base / (dear * dear) + flow.input;
}

std::optional<double> unit_margin(const sim::PlayerView& view, const sim::Market& market,
                                  const std::string& good) {
    const auto entry = view.episode().commodities.find(good);
    if (entry == view.episode().commodities.end()) return std::nullopt;
    double margin = price_of(view, market, good) -
                    sim::making_cost(view.registry().commodity(good).base_price);
    for (const data::RecipeInput& input : entry->second.inputs) {
        const auto found = market.goods.find(input.commodity);
        if (found == market.goods.end() || found->second.sellers.empty()) return std::nullopt;
        margin -= input.amount *
                  (found->second.price -
                   sim::making_cost(view.registry().commodity(input.commodity).base_price));
    }
    return margin;
}

double route_margin(const sim::PlayerView& view, const sim::Route& route) {
    double margin = 0;
    for (std::size_t i = 0; i < route.stops.size(); ++i) {
        const sim::Stop& stop = route.stops[i];
        const sim::Stop& next = route.stops[(i + 1) % route.stops.size()];
        if (!stop.market || !next.market) continue;
        const sim::Market* buy = view.market_hub(*stop.market);
        const sim::Market* sell = view.market_hub(*next.market);
        if (!buy || !sell) continue;
        for (const auto& [good, units] : stop.cargo)
            margin += units * static_cast<double>(price_of(view, *sell, good) -
                                                  price_of(view, *buy, good));
    }
    return margin;
}

std::optional<sim::Journey> route_journey(const sim::PlayerView& view, const sim::Route& route,
                                          int merchant) {
    sim::Journey round;
    for (std::size_t i = 0; i < route.stops.size(); ++i) {
        const sim::Stop& stop = route.stops[i];
        const sim::Stop& next = route.stops[(i + 1) % route.stops.size()];
        if (!stop.market || !next.market) return std::nullopt;
        const std::optional<sim::Journey> leg =
            view.journey_between(*stop.market, *next.market, stop.transporter, merchant);
        if (!leg) return std::nullopt;
        round.ticks += leg->ticks;
        round.tiles += leg->tiles;
        round.signposts.insert(round.signposts.end(), leg->signposts.begin(),
                               leg->signposts.end());
    }
    return round;
}

double expected_cost(const sim::PlayerView& view, const sim::EncounterView& met,
                     sim::CombatChoice choice) {
    double cargo = 0;
    for (const auto& [good, count] : view.merchant(met.merchant).cargo.counts())
        cargo += count * view.registry().commodity(good).base_price;
    const double captured = cargo + view.ransom();
    const auto lost = [](int odds) { return (100 - odds) / 100.0; };

    const double fight = lost(met.fight_odds) * captured;
    switch (choice) {
    case sim::CombatChoice::Fight:
        return fight;
    case sim::CombatChoice::Parley:
        // A bribe turned down leads to a fight.
        return met.parley_odds / 100.0 * met.bribe + lost(met.parley_odds) * fight;
    case sim::CombatChoice::Flee:
        return lost(met.flee_odds) * captured;
    case sim::CombatChoice::Abandon:
        return met.abandon_odds / 100.0 * cargo + lost(met.abandon_odds) * captured;
    }
    return captured;
}

}  // namespace opente::ai
