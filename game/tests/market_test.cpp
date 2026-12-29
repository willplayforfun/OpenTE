// Checks market rules against the extracted game data:
//
//   market_test <path to game_data>
//
// Covers outdated goods and the demand a good gathers over time.

#include <filesystem>
#include <iostream>
#include <string>

#include "sim/market.h"
#include "support.h"

using namespace opente;
using namespace opente::test;

namespace {

/// Salted fish leaves fresh fish outdated.
void test_outdated(const data::DataRegistry& registry) {
    auto session = start_rich(registry, "ep03");
    if (!session) {
        check(false, "ep03 cannot be started");
        return;
    }
    build_markets(*session, registry, 4);
    run(*session, 10);

    int before = 0;
    for (const sim::Market& market : session->economy().markets()) {
        const auto fish = market.goods.find("fish");
        if (fish == market.goods.end()) continue;
        check(!session->economy().outdated(market, "fish"), "fish is outdated too soon");
        if (fish->second.demand_cap_units > 0) ++before;
    }
    check(before > 0, "no market asks for fish, so nothing is tested");

    nlohmann::json state = sim::write_state(*session);
    state["technologies"].push_back("ep03.tslt");
    session = sim::read_state(registry, state);
    run(*session, 1);

    for (const sim::Market& market : session->economy().markets()) {
        const auto fish = market.goods.find("fish");
        if (fish == market.goods.end()) continue;
        check(market.goods.count("sfsh") == 1, "no salted fish after its advance");
        check(session->economy().outdated(market, "fish"), "fish is not outdated");
        check(fish->second.demand_cap_units == 0, "outdated fish still has room to save");
        bool workshop = false;
        for (const sim::Member& member : market.members)
            workshop |= data::building_tag(member.id) == "sltr";
        if (!workshop)
            check(!session->economy().demanded(market, "fish"), "outdated fish is asked for");
    }
}

void test_gathered_demand() {
    sim::MarketGood good = sim::new_good(10);
    good.pool = 30;
    good.pool_before = 10;
    good.workshop_want = 5;
    sim::gather_demand(good, 3);
    check(good.demand == 25, "demand is not the pool's change plus what workshops want");

    good.pool_before = good.pool;
    good.workshop_want = 0;
    sim::gather_demand(good, 3);
    sim::gather_demand(good, 3);
    check(good.demand == 25, "demand was lost in a short quiet spell");
    sim::gather_demand(good, 3);
    check(good.demand == 0, "demand outlasted a long quiet spell");
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "usage: market_test <path to game_data>\n";
        return 2;
    }
    try {
        const auto registry = data::DataRegistry::load(std::filesystem::path(argv[1]));
        test_outdated(registry);
        test_gathered_demand();
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
    if (failures != 0) std::cerr << failures << " failure(s)\n";
    else std::cout << "market_test passed\n";
    return failures == 0 ? 0 : 1;
}
