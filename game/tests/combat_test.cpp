// Checks bandit encounters, first the rules alone and then, given the extracted
// game data, in a running game:
//
//   combat_test [path to game_data]

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "data/registry.h"
#include "sim/combat.h"
#include "sim/game_session.h"
#include "sim/save_game.h"

using namespace opente;
namespace combat = opente::sim::combat;

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    if (ok) return;
    ++failures;
    std::cerr << "FAIL: " << what << '\n';
}

combat::Fighter fighter(const std::string& type, int attack, int defense, int range,
                        int speed) {
    combat::Fighter f;
    f.type = type;
    f.attack = attack;
    f.defense = defense;
    f.range = range;
    f.speed = speed;
    return f;
}

void rules() {
    sim::Random random(1);
    const combat::Fighter rifleman = fighter("rifl", 12, 3, 30, 10);
    const combat::Fighter brigand = fighter("prim", 1, 1, 1, 10);
    const std::vector<combat::Fighter> guards(4, rifleman);
    const std::vector<combat::Fighter> bandits(3, brigand);

    // Parties.
    const std::vector<combat::BanditKind> kinds{{"prim", 3}};
    check(combat::muster_bandits(10, kinds, random).size() == 3, "a force of 10 raises 3");
    check(combat::muster_bandits(1000, kinds, random).size() == 8, "no more than 8 come");
    check(combat::muster_bandits(0, kinds, random).empty(), "no force, no bandits");
    check(combat::muster_bandits(10, {}, random).empty(), "no types, no bandits");

    combat::Group group = combat::group_of(
        {fighter("a", 1, 1, 1, 1), fighter("b", 4, 4, 1, 1), fighter("a", 1, 1, 1, 1),
         fighter("b", 4, 4, 1, 1)});
    check(group.type == "b" && group.size == 2, "a tie goes to the stronger type");
    check(combat::group_of(std::vector<combat::Fighter>(7, brigand)).size == 3, "a horde");
    check(combat::group_of(bandits).size == 1, "a band");

    // The fight.
    check(combat::fight_odds({}, bandits) == 0, "no guards, no chance");
    check(combat::fight_odds(guards, bandits) > 55, "riflemen against brigands look strong");
    int wins = 0;
    for (int i = 0; i < 200; ++i) {
        const combat::FightResult result = combat::fight(guards, bandits, random);
        wins += result.won;
        check(result.guard_fell.size() == guards.size(), "a fate for every guard");
        if (result.won) check(result.bandits_killed == 3, "a win kills them all");
    }
    check(wins == 200, "riflemen beat brigands");
    const combat::FightResult none = combat::fight({}, bandits, random);
    check(!none.won && none.bandits_killed == 0, "no guards, lost at once");
    // Fighters that cannot reach far must walk up to each other.
    for (int i = 0; i < 200; ++i) {
        const combat::FightResult result = combat::fight(
            {fighter("g", 2, 2, 1, 10), fighter("g", 2, 2, 25, 10)},
            {fighter("b", 2, 2, 1, 20), fighter("b", 2, 2, 3, 7)}, random);
        check(result.won || result.guard_fell == std::vector<bool>(2, true),
              "a fight ends with one side down");
    }

    // The ways out.
    const std::vector<combat::Fighter> pace(2, brigand);
    check(combat::flee_odds(20, pace, 0) == 30, "flee odds");
    check(combat::flee_odds(20, pace, 33) == 53, "flee odds with Escape Artist");
    check(combat::abandon_odds(20, pace, 0) == 38, "abandon odds");
    check(combat::bribe({{10, 5, 7.0f, false, false}}, 30, 1.2000000476837158f) == 70,
          "the bribe");
    check(combat::parley_odds(50, 120, 30, {}, 0, 0) == 69, "parley odds");
    check(combat::loot_strength({{10, 5, 10.0f, false, false}}, 0, 0.9f, 10.0f) == 1,
          "100 coins of loot make 1 force");
    check(combat::loot_strength({}, 1000, 0.9f, 10.0f) == 10, "coins count as loot");
    const int won = combat::winnings(3, 7, random);
    check(won >= 100 && won < 200, "winnings");

    check(std::string(combat::presence_word(0)) == "none" &&
              std::string(combat::presence_word(5)) == "unco" &&
              std::string(combat::presence_word(21)) == "freq",
          "presence words");
    check(std::string(combat::force_word(5, 3)) == "weak" &&
              std::string(combat::force_word(27, 3)) == "mass",
          "force words");
}

void run(sim::GameSession& session, int ticks) {
    for (int i = 0; i < ticks; ++i) session.advance(sim::GameSession::kTickMs);
}

/// A game with one merchant hired.
std::unique_ptr<sim::GameSession> game_with_merchant(const data::DataRegistry& registry,
                                                     int seed = 7) {
    auto session = sim::GameSession::start(
        registry, {"ep02", 0, 1, static_cast<std::uint32_t>(seed)});
    if (!session) return nullptr;
    const std::vector<int> offered = session->hire_candidates();
    if (offered.empty() || session->hire_merchant(offered.front()) != sim::Hiring::Hired)
        return nullptr;
    run(*session, 20);
    return session;
}

std::string first_cargo(const data::DataRegistry& registry) {
    return registry.episode("ep02").commodities.begin()->first;
}

/// Arms the merchant and loads it, then brings bandits on it.
bool ambush(const data::DataRegistry& registry, sim::GameSession& session, int guards) {
    sim::Merchant& merchant = *session.find_merchant(0);
    merchant.cargo = {{first_cargo(registry), 4}};
    merchant.guards.assign(static_cast<std::size_t>(guards),
                           registry.episode("ep02").guards.front());
    return session.force_encounter(0);
}

void in_game(const data::DataRegistry& registry) {
    const std::vector<sim::CombatChoice> choices{
        sim::CombatChoice::Fight, sim::CombatChoice::Parley, sim::CombatChoice::Flee,
        sim::CombatChoice::Abandon};
    std::vector<int> seen(7, 0);

    for (int trial = 0; trial < 120; ++trial) {
        auto session = game_with_merchant(registry, 100 + trial);
        check(session != nullptr, "a game with a merchant");
        if (!session) return;
        const sim::CombatChoice choice = choices[static_cast<std::size_t>(trial % 4)];
        if (!ambush(registry, *session, trial % 3 == 0 ? 0 : 4)) {
            // A headquarters region without signposts would make this vacuous.
            check(false, "an encounter can be forced");
            return;
        }
        run(*session, 1);
        const long long tick = session->tick();
        run(*session, 10);
        check(session->tick() == tick, "the clock stands still during an encounter");

        const std::optional<sim::EncounterView> view = session->encounter();
        check(view.has_value() && !view->bandits.empty() && view->can_parley,
              "the encounter can be seen");
        if (!view) return;

        // A save made now comes back to the same encounter.
        auto loaded = sim::read_state(registry, sim::write_state(*session));
        check(loaded->encounter().has_value() &&
                  loaded->encounter()->bandits == view->bandits &&
                  loaded->encounter()->bribe == view->bribe,
              "the encounter survives saving");

        const int money = session->money();
        const std::optional<sim::CombatReport> report = session->resolve_encounter(choice);
        check(report.has_value(), "the choice is taken");
        if (!report) continue;
        ++seen[static_cast<std::size_t>(report->outcome)];
        check(!session->encounter(), "the encounter is over");

        const sim::Merchant& after = *session->find_merchant(0);
        switch (report->outcome) {
        case sim::CombatOutcome::Won:
        case sim::CombatOutcome::RefusedWon:
            check(session->money() == money + report->coins, "winnings are paid");
            check(!after.cargo.empty(), "a winner keeps the cargo");
            break;
        case sim::CombatOutcome::Lost:
        case sim::CombatOutcome::Caught:
        case sim::CombatOutcome::RefusedLost: {
            const int bribe =
                report->outcome == sim::CombatOutcome::RefusedLost ? report->bribe : 0;
            check(session->money() == money - report->ransom - bribe, "the ransom is paid");
            check(after.cargo.empty() && after.guards.empty() && after.route.empty() &&
                      after.region == session->home().region,
                  "a captured merchant is home with nothing");
            const std::vector<sim::TradeEvent> told = session->take_trade_events();
            check(!told.empty() && told.back().kind == sim::TradeEvent::Kind::Captured,
                  "the family hears of a capture");
            break;
        }
        case sim::CombatOutcome::Bribed:
            check(session->money() == money - report->bribe, "the bribe is paid");
            check(!after.cargo.empty(), "a briber keeps the cargo");
            break;
        case sim::CombatOutcome::GotAway:
            check(session->money() == money, "getting away costs nothing");
            check(after.cargo.empty() == (choice == sim::CombatChoice::Abandon),
                  "only abandoning loses the cargo");
            break;
        }
        const long long resumed = session->tick();
        run(*session, 2);
        check(session->tick() > resumed, "the clock runs again");
    }
    std::cout << "outcomes (won, lost, bribed, refused won, refused lost, got away, caught):";
    for (int n : seen) std::cout << ' ' << n;
    std::cout << '\n';

    // Crossings meet bandits, but not with combat off.
    for (const bool enabled : {true, false}) {
        auto session = game_with_merchant(registry);
        if (!session) return;
        session->set_combat_enabled(enabled);
        check(session->bandits_about() == enabled, "bandits are about only with combat on");
        // Send it from one signpost to another, all over the map.
        std::vector<sim::Destination> targets;
        for (int r = 0; r < session->world().region_count(); ++r)
            for (const auto& point : session->world().region(r).special_points())
                targets.push_back(
                    {r, {static_cast<int>(point.x), static_cast<int>(point.y)}});
        int met = 0;
        int crossings = 0;
        std::size_t next = 0;
        int region = session->find_merchant(0)->region;
        session->equip_merchant(0, "hors");
        for (int tick = 0; tick < 40000 && crossings < 40; ++tick) {
            run(*session, 1);
            if (session->encounter()) {
                ++met;
                session->resolve_encounter(sim::CombatChoice::Flee);
            }
            const sim::Merchant& m = *session->find_merchant(0);
            if (m.region != region) ++crossings;
            region = m.region;
            if (tick % 150 == 0 && m.crossing_ticks < 0) {
                const sim::Destination& to = targets[next++ % targets.size()];
                session->send_merchant(0, to.region, to.tile.x, to.tile.y);
            }
        }
        std::cout << "with combat " << (enabled ? "on: " : "off: ") << crossings
                  << " changes of region, met " << met << '\n';
        check(enabled ? met > 0 : met == 0, "encounters on the road");
    }

    // A patrol makes a signpost safe only while it lasts.
    auto session = game_with_merchant(registry);
    if (!session) return;
    check(session->force_event("patr"), "a patrol starts");
    const std::string signpost = session->events().active().back().signpost;
    const auto at = session->world().find_signpost(signpost);
    check(at.has_value(), "the patrol is at a signpost");
    if (!at) return;
    check(session->events().bandit_presence(at->region, signpost) == 0 &&
              session->events().bandit_force(at->region, signpost) == 0,
          "no bandits under patrol");
    for (int tick = 0; tick < 100000 && !session->events().on_signpost(at->region, signpost)
                                             .empty();
         ++tick)
        run(*session, 1);
    const data::Signpost& usual = registry.episode("ep02").signs.at(signpost);
    if (session->events().on_signpost(at->region, signpost).empty())
        check(session->events().bandit_presence(at->region, signpost) == usual.peril &&
                  session->events().bandit_force(at->region, signpost) == usual.force,
              "bandits return after a patrol");
}

}  // namespace

int main(int argc, char** argv) {
    rules();
    if (argc > 1) in_game(data::DataRegistry::load(std::filesystem::path(argv[1])));
    if (failures == 0) std::cout << "combat_test: all passed\n";
    return failures == 0 ? 0 : 1;
}
