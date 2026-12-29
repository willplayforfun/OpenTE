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

#include "support.h"

using namespace opente;
using namespace opente::test;

namespace {

int dwellings(const sim::GameSession& session) {
    int count = 0;
    for (int r = 0; r < session.world().region_count(); ++r)
        for (const world::PlacedBuilding& b : session.world().region(r).buildings())
            if (data::building_tag(b.id) == "dwel") ++count;
    return count;
}

/// A game with markets that have been trading for a while.
std::unique_ptr<sim::GameSession> game_with_markets(const data::DataRegistry& registry,
                                                    const std::string& id) {
    auto session = start_rich(registry, id);
    if (!session) return nullptr;
    build_markets(*session, registry, 4);
    run(*session, 100);
    session->take_event_notices();
    return session;
}

/// Starts one type of event in a fresh game and checks what it does.
bool test_type(const data::DataRegistry& registry, const std::string& episode,
               const std::string& type) {
    auto session = game_with_markets(registry, episode);
    const std::string what = episode + " " + type + ": ";
    const std::size_t before = session->events().active().size();
    const int houses = dwellings(*session);
    if (!session->start_event(type)) return false;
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
    auto session = game_with_markets(registry, id);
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
    // Only the events that need nothing to be there are sure to happen: no advance
    // is bought here, so a good may be missing, and a region may have no market.
    const bool due = std::any_of(
        episode.historical_events.begin(), episode.historical_events.end(),
        [&](const data::HistoricalEvent& e) {
            const data::EventType& type = registry.event(e.type);
            const bool needs_goods = type.food != 0 || type.luxury != 0 ||
                                     type.medicine != 0 || type.military != 0;
            return !needs_goods && type.scope != "mark" && e.year > episode.start_year &&
                   e.year <= episode.start_year + 100;
        });
    check(!due || historical > 0, id + ": no scripted event happened");
    std::cout << id << ": " << historical << " historical and " << random
              << " random events in 120 years, at most " << most << " at once\n";
}

/// A game with events turned off never has one start by itself, loaded or not.
void test_turned_off(const data::DataRegistry& registry, const std::string& id) {
    auto started = sim::GameSession::start(
        registry, {.episode_id = id,
                   .seed = 12345,
                   .preferences = {.random_events = false, .historical_events = false}});
    if (!started) {
        check(false, id + ": could not start");
        return;
    }
    auto session = sim::read_state(registry, sim::write_state(*started));
    const int years = registry.episode(id).ticks_per_year * 60;
    run(*session, years);
    check(session->take_event_notices().empty(), id + ": events happen though turned off");
    session->set_preferences({});
    run(*session, years);
    check(!session->take_event_notices().empty(), id + ": no events once turned on again");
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
