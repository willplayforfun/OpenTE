// Checks that families other than the local one can act, against the extracted
// game data:
//
//   family_test <path to game_data>
//
// A second family is driven by commands: it hires, sets a merchant on a route,
// buys an advance and builds, and only its own money moves.

#include <iostream>
#include <string>
#include <vector>

#include "support.h"

using namespace opente;
using namespace opente::test;
using namespace opente::sim;

namespace {

void test_commands(const data::DataRegistry& registry) {
    auto session = start_rich(registry, "ep02");
    if (!session || session->players().size() < 2) {
        check(false, "no game with a second family");
        return;
    }
    session->set_preferences({.combat = false});
    const int local = session->local();
    int rival = 0;
    for (const Player& player : session->players())
        if (player.number != local) rival = player.number;
    const int before = session->money(local);
    const auto ask = [&](command::Action action) {
        return session->apply({rival, std::move(action)});
    };

    const std::vector<int> offered = session->hire_candidates(rival);
    check(!offered.empty(), "the rival is offered no merchants");
    if (offered.empty()) return;
    const Result hired = ask(command::Hire{offered.front()});
    check(hired.done() && hired.merchant == 0, "the rival cannot hire");
    check(session->find_merchant(0)->owner == rival, "the merchant is not the rival's");
    check(session->money(local) == before, "the local family paid for the rival");
    check(session->hire_candidates(local).size() == 3, "the rival's hire shortens our list");

    // A family cannot give orders to another's merchant.
    check(!session->apply({local, command::MoveMerchant{0, 0, 1, 1}}).done(),
          "a family moved a rival's merchant");
    check(!session->apply({local, command::ClearOrders{0}}).done(),
          "a family cleared a rival's orders");

    build_markets(*session, registry, 2);  // paid for by the local family
    const int settled = session->money(local);
    const std::vector<Market> markets = session->economy().markets();
    bool routed = false;
    for (std::size_t a = 0; a < markets.size() && !routed; ++a) {
        for (std::size_t b = 0; b < markets.size() && !routed; ++b) {
            if (a == b) continue;
            Route route{.name = "theirs"};
            for (const std::size_t m : {a, b}) {
                Stop stop;
                stop.market = markets[m].ref();
                route.stops.push_back(stop);
            }
            for (std::size_t s = 0; s < route.stops.size(); ++s) {
                const auto usable = session->stop_transporters(rival, route, s);
                if (!usable.empty()) route.stops[s].transporter = usable.front();
            }
            if (ask(command::SaveRoute{route, ""}).done())
                routed = ask(command::Embark{0, "theirs"}).done();
        }
    }
    check(routed, "the rival cannot set up a route");
    check(session->routes(rival).size() == 1 && session->routes(local).empty(),
          "the rival's route is not its own");

    bool bought = false;
    for (int tick = 0; tick < 3000 && !bought; tick += 100) {
        run(*session, 100);
        for (const std::string& id : session->advances().ids())
            if (!bought && ask(command::BuyAdvance{id}).done()) bought = true;
    }
    check(bought, "the rival cannot buy an advance");

    // Its graduating merchant waits for its answer while the clock runs.
    check(session->offer_ability(0), "the rival's merchant can learn nothing");
    if (session->graduating(rival)) {
        const long long tick = session->tick();
        const double x = session->find_merchant(0)->x, y = session->find_merchant(0)->y;
        session->advance(GameSession::kTickMs);
        session->advance(GameSession::kTickMs);
        check(session->tick() > tick, "a rival's question stops the clock");
        check(session->find_merchant(0)->x == x && session->find_merchant(0)->y == y,
              "a merchant moves while its family is deciding");
        const int pick = session->find_merchant(0)->offer.front();
        check(ask(command::ChooseAbility{0, pick}).done(), "the rival cannot choose");
    }

    const std::string state = write_state(*session).dump();
    auto copy = read_state(registry, write_state(*session));
    check(write_state(*copy).dump() == state, "two families do not survive saving");
    check(copy->routes(rival).size() == 1, "the rival's route is lost");
    check(session->money(local) >= settled,
          "the local family was charged for the rival");
}

}  // namespace

int main(int argc, char** argv) {
    return run_on_data(argc, argv, "family_test", test_commands);
}
