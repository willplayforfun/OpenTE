#pragma once

// What the tests share: counting failures, running a test on the game data, and
// setting up games to try things in.

#include <exception>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "data/building_id.h"
#include "data/registry.h"
#include "sim/construction.h"
#include "sim/game_session.h"
#include "sim/save_game.h"

namespace opente::test {

inline int failures = 0;

inline void check(bool ok, const std::string& what) {
    if (ok) return;
    ++failures;
    std::cerr << "FAIL: " << what << '\n';
}

/// Reports how the test `name` went; what its `main` returns.
inline int finish(const std::string& name) {
    if (failures != 0) std::cerr << name << ": " << failures << " failure(s)\n";
    else std::cout << name << " passed\n";
    return failures == 0 ? 0 : 1;
}

/// The `main` of a test that needs game data: gives `tests` the data named on
/// the command line.
template <class Tests>
int run_on_data(int argc, char** argv, const std::string& name, Tests tests) {
    if (argc != 2) {
        std::cerr << "usage: " << name << " <path to game_data>\n";
        return 2;
    }
    try {
        tests(data::DataRegistry::load(std::filesystem::path(argv[1])));
    } catch (const std::exception& e) {
        check(false, e.what());
    }
    return finish(name);
}

/// Runs the clock, giving every merchant that asks the first ability it is
/// offered: the clock stands still until it has one.
inline void run(sim::GameSession& session, int ticks) {
    for (int i = 0; i < ticks; ++i) {
        while (const auto merchant = session.graduating())
            session.apply({session.local(),
                           sim::command::ChooseAbility{
                               *merchant,
                               session.find_merchant(*merchant)->offer.front()}});
        session.advance(sim::GameSession::kTickMs);
    }
}

/// Does something for the family played at this machine.
inline sim::Result act(sim::GameSession& session, sim::command::Action action) {
    return session.apply({session.local(), std::move(action)});
}

/// A new game with money enough to do anything. Null if it cannot be started.
inline std::unique_ptr<sim::GameSession> start_rich(const data::DataRegistry& registry,
                                                    const std::string& episode) {
    const auto started = sim::GameSession::start(
        registry, {.episode_id = episode, .family = 0, .colour = 1, .seed = 12345});
    if (!started) return nullptr;
    nlohmann::json state = sim::write_state(*started);
    for (nlohmann::json& player : state["players"]) player["money"] = 10'000'000;
    return sim::read_state(registry, state);
}

/// Builds up to `most` markets in each region, beside the farms, mines and
/// workshops already there.
inline void build_markets(sim::GameSession& session, const data::DataRegistry& registry,
                          int most) {
    const int owner = session.human().number;
    for (int r = 0; r < session.world().region_count(); ++r) {
        const std::string id = session.world().region(r).culture_set() + ".mark";
        const std::vector<world::PlacedBuilding> standing = session.world().region(r).buildings();
        int built = 0;
        for (const world::PlacedBuilding& near : standing) {
            if (built == most) break;
            if (data::building_tag(near.id) == "dwel") continue;
            for (int reach = 2; reach <= 5; ++reach) {
                if (sim::build(session, registry, r, id, near.x + reach, near.y, owner) ||
                    sim::build(session, registry, r, id, near.x, near.y + reach, owner)) {
                    ++built;
                    break;
                }
            }
        }
    }
    session.refresh_markets();
}

}  // namespace opente::test
