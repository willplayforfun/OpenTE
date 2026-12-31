#include "sim/market.h"

#include <algorithm>

namespace opente::sim {

MarketGood new_good(int base) {
    MarketGood good;
    good.base = base;
    good.price = static_cast<float>(base);
    return good;
}

void join_buyers(MarketGood& good, int buyer) {
    if (std::find(good.buyers.begin(), good.buyers.end(), buyer) == good.buyers.end())
        good.buyers.push_back(buyer);
}

void join_buyers_ahead(MarketGood& good, int buyer, const std::function<bool(int)>& ahead) {
    if (std::find(good.buyers.begin(), good.buyers.end(), buyer) != good.buyers.end()) return;
    good.buyers.insert(std::find_if_not(good.buyers.begin(), good.buyers.end(), ahead), buyer);
}

void gather_demand(MarketGood& good, int reset_after) {
    const int added = good.pool - good.pool_before + good.workshop_want;
    good.demand = std::max(0LL, good.demand + added);
    if (added != 0) {
        good.quiet_ticks = 0;
    } else if (++good.quiet_ticks >= reset_after) {
        good.demand = 0;
        good.quiet_ticks = 0;
    }
}

void match(MarketGood& good, const Buyers& buyers,
           const std::function<void(int, const Offer&, int)>& sale) {
    const int price = static_cast<int>(good.price);
    while (!good.sellers.empty() && !good.buyers.empty()) {
        const int buyer = good.buyers.front();
        good.buyers.pop_front();
        const bool local = buyer == kLocalConsumer;
        if (local ? price > good.pool : !buyers.wants(buyer)) continue;

        // Its own unit first, then one of the same family's, then the oldest.
        auto chosen = good.sellers.begin();
        if (!local) {
            const auto own = std::find_if(good.sellers.begin(), good.sellers.end(),
                                          [&](const Offer& o) { return o.seller == buyer; });
            const int family = buyers.owner_of(buyer);
            const auto kin = std::find_if(good.sellers.begin(), good.sellers.end(),
                                          [&](const Offer& o) {
                                              return family != 0 && o.owner == family;
                                          });
            if (own != good.sellers.end()) chosen = own;
            else if (kin != good.sellers.end()) chosen = kin;
        }
        const Offer offer = *chosen;
        good.sellers.erase(chosen);
        sale(buyer, offer, price);

        if (local) {
            good.pool -= price;
            if (price <= good.pool) good.buyers.push_back(buyer);
        } else if (buyers.wants(buyer)) {
            good.buyers.push_back(buyer);
        }
    }
}

void update_price(MarketGood& good, const data::EconomyConfig& config, int dwellings,
                  int largest, int roll) {
    const float base = static_cast<float>(good.base);
    const float floor = static_cast<float>(least_price(good.base));
    const int offered = static_cast<int>(good.sellers.size());

    if (offered > 0) {
        const float fall = good.price > base ? config.price_fall_toward_base
                                             : config.price_fall_away_from_base;
        const float next = good.price * (1.0f - fall * static_cast<float>(offered) * 0.01f);
        good.price = std::max(next, floor);
        return;
    }

    const int wanted = good.pool + good.workshop_want + good.merchant_want;
    if (wanted <= 0) return;
    const float ratio = largest > 0 ? static_cast<float>(largest + dwellings) /
                                          (2.0f * static_cast<float>(largest))
                                    : 1.0f;
    const float drift = (base / good.price - static_cast<float>(roll) / 1000.0f) *
                        (static_cast<float>(wanted) / good.price) * ratio * 0.01f;
    const bool away = (good.price <= base) == (drift < 0);
    const float step = away ? config.price_step_away_from_base
                            : config.price_step_toward_base;
    const float next = good.price * (1.0f + step * drift);
    good.price = drift < 0 ? std::max(next, floor) : next;
}

void close_tick(MarketGood& good, const data::EconomyConfig& config) {
    good.history.push_back(good.price);
    while (static_cast<int>(good.history.size()) > config.price_history)
        good.history.pop_front();
    const float cap = static_cast<float>(good.demand_cap_units) * good.price;
    if (static_cast<float>(good.pool) > cap) good.pool = static_cast<int>(cap);
}

}  // namespace opente::sim
