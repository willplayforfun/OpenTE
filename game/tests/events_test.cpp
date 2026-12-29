// Checks events against the extracted game data:
//
//   events_test <path to game_data>
//
// For every episode it builds some markets, starts each type of event and
// checks what it does, then plays on for many years and tallies what happened
// by itself.

#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "data/building_id.h"
#include "data/registry.h"
#include "sim/construction.h"
#include "sim/game_session.h"
#include "sim/save_game.h"

using namespace opente;
using nlohmann::json;

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    if (ok) return;
    ++failures;
    std::cerr << "FAIL: " << what << '\n';
}

void run(sim::GameSession& session, int ticks) {
    for (int i = 0; i < ticks; ++i) session.advance(sim::GameSession::kTickMs);
}

/// Builds a few markets in each region, beside the buildings already there.
void build_markets(sim::GameSession& session, const data::DataRegistry& registry) {
    const int owner = session.human().number;
    for (int r = 0; r < session.world().region_count(); ++r) {
        const std::string id = session.world().region(r).culture_set() + ".mark";
        const std::vector<world::PlacedBuilding> standing = session.world().region(r).buildings();
        int built = 0;
        for (const world::PlacedBuilding& near : standing) {
            if (built == 4) break;
            for (int reach = 2; reach <= 4; ++reach) {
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

int dwellings(const sim::GameSession& session) {
    int count = 0;
    for (int r = 0; r < session.world().region_count(); ++r)
        for (const world::PlacedBuilding& b : session.world().region(r).buildings())
            if (data::building_tag(b.id) == "dwel") ++count;
    return count;
}

std::unique_ptr<sim::GameSession> rich_game(const data::DataRegistry& registry,
                                            const std::string& id) {
    auto started = sim::GameSession::start(registry, {id, 0, 1, 12345});
    if (!started) return nullptr;
    json state = sim::write_state(*started);
    for (json& player : state["players"]) player["money"] = 10'000'000;
    auto session = sim::read_state(registry, state);
    build_markets(*session, registry);
    run(*session, 100);
    session->take_event_notices();
    return session;
}

/// Starts one type of event in a fresh game and checks what it does.
bool test_type(const data::DataRegistry& registry, const std::string& episode,
               const std::string& type) {
    auto session = rich_game(registry, episode);
    const std::string what = episode + " " + type + ": ";
    const std::size_t before = session->events().active().size();
    const int houses = dwellings(*session);
    if (!session->force_event(type)) return false;
    check(session->events().active().size() == before + 1, what + "it is not running");
    const sim::ActiveEvent event = session->events().active().back();
    const data::EventType& kind = registry.event(type);
    check((kind.scope == "mark") == event.market.has_value(), what + "wrong target");
    check(event.ticks_left >= 0, what + "negative length");

    const sim::Events& events = session->events();
    int touched = 0;
    for (const sim::Market& market : session->economy().markets()) {
        if (events.on_market(market).empty()) continue;
        ++touched;
        for (const auto& [good, state] : market.goods) {
            const int coins = events.demand_coins(market, good, 100);
            check(coins >= 1, what + "demand fell to nothing");
            if (type == "warr") check(coins == 250, what + "war is not 2.5 times");
            if (type == "shor")
                check(coins == (good == event.good ? 300 : 100), what + "wrong shortage");
        }
        if (type == "stri") check(events.struck(market), what + "no strike");
        if (type == "icon") check(events.temples_idle(market), what + "temples are busy");
    }
    if (kind.scope != "sign" && !session->economy().markets().empty() && kind.scope == "mark")
        check(touched == 1, what + "not exactly one market");
    if (type == "cwar") check(dwellings(*session) <= houses, what + "houses appeared");

    run(*session, event.ticks_left + 1);
    for (const sim::ActiveEvent& left : session->events().active())
        check(left.serial != event.serial, what + "it did not end");
    bool started_told = false, ended_told = false;
    for (const sim::EventNotice& notice : session->take_event_notices()) {
        if (notice.event.serial != event.serial) continue;
        (notice.started ? started_told : ended_told) = true;
    }
    check(started_told && ended_told, what + "not told of");
    return true;
}

/// Plays on for a long time, counting what starts of its own accord.
void soak(const data::DataRegistry& registry, const std::string& id,
          std::map<std::string, int>& tally) {
    auto session = rich_game(registry, id);
    const data::Episode& episode = registry.episode(id);
    const int ticks = episode.ticks_per_year * 120;
    int historical = 0, random = 0, most = 0;
    for (int i = 0; i < ticks; ++i) {
        session->advance(sim::GameSession::kTickMs);
        for (const sim::EventNotice& notice : session->take_event_notices()) {
            if (!notice.started) continue;
            ++tally[notice.event.type];
            (notice.event.record.empty() ? random : historical) += 1;
        }
        most = std::max(most, static_cast<int>(session->events().active().size()));
    }
    check(episode.random_events.empty() == (random == 0), id + ": random events are wrong");
    const bool due = std::any_of(
        episode.historical_events.begin(), episode.historical_events.end(),
        [&](const data::HistoricalEvent& e) {
            return e.year > episode.start_year && e.year <= episode.start_year + 100;
        });
    check(!due || historical > 0, id + ": no scripted event happened");
    std::cout << id << ": " << historical << " historical and " << random
              << " random events in 120 years, at most " << most << " at once\n";
}

/// A game with events turned off never has one start by itself, loaded or not.
void test_turned_off(const data::DataRegistry& registry, const std::string& id) {
    sim::NewGameSettings settings{id, 0, 1, 12345};
    settings.random_events = false;
    settings.historical_events = false;
    auto started = sim::GameSession::start(registry, settings);
    if (!started) {
        check(false, id + ": could not start");
        return;
    }
    auto session = sim::read_state(registry, sim::write_state(*started));
    run(*session, registry.episode(id).ticks_per_year * 60);
    check(session->take_event_notices().empty(), id + ": events happen though turned off");
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "usage: events_test <path to game_data>\n";
        return 2;
    }
    const data::DataRegistry registry =
        data::DataRegistry::load(std::filesystem::path(argv[1]));

    std::map<std::string, int> tally;
    for (const auto& [id, episode] : registry.episodes()) soak(registry, id, tally);
    test_turned_off(registry, "ep06");

    // Every type starts, does its part and ends in some episode.
    for (const char* type :
         {"amba", "binv", "blig", "civi", "cwar", "fami", "icon", "mobi", "outb",
          "patr", "plag", "quak", "raid", "shor", "stri", "typh", "warr"}) {
        std::string where;
        for (const auto& [id, episode] : registry.episodes()) {
            if (episode.random_events.empty()) continue;
            if (test_type(registry, id, type)) {
                where = id;
                break;
            }
        }
        check(!where.empty(), std::string(type) + " can happen in no episode");
        std::cout << type << ": tried in " << where << ", " << tally[type]
                  << " by themselves\n";
    }

    std::cout << (failures ? "FAILED" : "OK") << '\n';
    return failures ? 1 : 0;
}
