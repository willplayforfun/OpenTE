// Checks saved games against the extracted game data:
//
//   save_test <path to game_data>
//
// For every episode it sets up a busy game, saves it, loads the save, and runs
// the original and the copy side by side. Anything that affects the game but is
// missing from the save makes the two drift apart.

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "core/save_store.h"
#include "data/building_id.h"
#include "data/registry.h"
#include "sim/abilities.h"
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

/// Where two states first differ, for a failure message.
std::string difference(const json& a, const json& b) {
    const json patch = json::diff(a, b);
    return patch.empty() ? "" : " first difference: " + patch.front().dump().substr(0, 300);
}

void same(const sim::GameSession& a, const sim::GameSession& b, const std::string& when) {
    const json left = sim::write_state(a), right = sim::write_state(b);
    check(left == right, when + difference(left, right));
}

void run(sim::GameSession& session, int ticks) {
    for (int i = 0; i < ticks; ++i) {
        // A new ability waiting to be picked would stop the clock.
        while (const auto merchant = session.graduating())
            session.choose_ability(
                *merchant,
                session.merchants()[static_cast<std::size_t>(*merchant)].offer.front());
        session.advance(sim::GameSession::kTickMs);
    }
}

/// Builds up to two markets in each region, beside the buildings already there.
void build_markets(sim::GameSession& session, const data::DataRegistry& registry) {
    const int owner = session.human().number;
    for (int r = 0; r < session.world().region_count(); ++r) {
        const std::string id = session.world().region(r).culture_set() + ".mark";
        const std::vector<world::PlacedBuilding> standing = session.world().region(r).buildings();
        int built = 0;
        for (const world::PlacedBuilding& near : standing) {
            if (built == 2) break;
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

/// Hires merchants and sets them on routes between pairs of markets.
int start_trading(sim::GameSession& session) {
    int embarked = 0;
    for (int hire = 0; hire < 3; ++hire) {
        const std::vector<int> offered = session.hire_candidates();
        if (offered.empty() ||
            session.hire_merchant(offered.front()) != sim::Hiring::Hired)
            break;
    }
    const std::vector<sim::Market> markets = session.economy().markets();
    for (std::size_t a = 0; a < markets.size(); ++a) {
        for (std::size_t b = 0; b < markets.size(); ++b) {
            const int merchant = embarked;
            if (merchant >= static_cast<int>(session.merchants().size())) return embarked;
            if (a == b) continue;
            sim::Route route;
            route.name = "route " + std::to_string(merchant);
            for (const std::size_t m : {a, b}) {
                sim::Stop stop;
                stop.market = sim::MarketRef{markets[m].region, markets[m].x, markets[m].y};
                route.stops.push_back(stop);
            }
            for (std::size_t s = 0; s < route.stops.size(); ++s) {
                const auto usable = session.stop_transporters(route, s);
                if (!usable.empty()) route.stops[s].transporter = usable.front();
            }
            if (!markets[a].goods.empty())
                route.stops[0].cargo[markets[a].goods.begin()->first] = 1;
            if (session.save_route(route, "")) continue;
            if (session.embark(merchant, route.name)) ++embarked;
        }
    }
    return embarked;
}

/// Saves and loads through the text of a file.
std::unique_ptr<sim::GameSession> reload(const data::DataRegistry& registry,
                                         const sim::GameSession& session) {
    sim::SaveDocument document;
    document.info.id = "test";
    sim::describe(document.info, session);
    document.state = sim::write_state(session);
    return sim::read_state(registry, sim::decode_save(sim::encode_save(document)).state);
}

void test_episode(const data::DataRegistry& registry, const std::string& id) {
    auto started = sim::GameSession::start(registry, {id, 0, 1, 12345});
    if (!started) {
        check(false, id + ": could not start");
        return;
    }
    // Money enough to do anything, given through the save itself.
    json rich = sim::write_state(*started);
    for (json& player : rich["players"]) player["money"] = 10'000'000;
    auto original = sim::read_state(registry, rich);
    check(sim::write_state(*original) == rich, id + ": a fresh game changes on loading");

    build_markets(*original, registry);
    const int embarked = start_trading(*original);
    int bought = 0;
    for (int round = 0; round < 6; ++round) {
        run(*original, 150);
        for (const std::string& advance : original->advances().ids())
            if (original->buy_advance(advance)) ++bought;
    }

    auto copy = reload(registry, *original);
    same(*original, *copy, id + ": the loaded game differs");
    // Compared often, so that a failure names the tick it began at.
    for (int step = 0; step < 40 && failures == 0; ++step) {
        run(*original, 50);
        run(*copy, 50);
        same(*original, *copy,
             id + ": the games drift apart by tick " + std::to_string(original->tick()));
    }
    std::cout << id << ": " << original->economy().markets().size() << " markets, "
              << original->merchants().size() << " merchants (" << embarked << " on routes), "
              << bought << " advances bought, tick " << original->tick() << ", "
              << sim::write_state(*original).dump().size() / 1024 << " KiB\n";
}

/// Gaining an ability: what it takes, that the choice stops the clock and that
/// a game saved while it waits still asks.
void test_abilities(const data::DataRegistry& registry) {
    for (const auto& [id, episode] : registry.episodes()) {
        if (episode.abilities.size() < 2 || episode.ability_thresholds.empty()) continue;
        sim::Merchant merchant;
        merchant.abilities = 1u << episode.abilities.front();
        sim::Random random(7);
        merchant.lifetime_earnings = episode.ability_thresholds.front() - 1;
        sim::consider_ability(merchant, registry, episode, true, random);
        check(merchant.offer.empty(), id + ": an ability offered too soon");
        ++merchant.lifetime_earnings;
        sim::consider_ability(merchant, registry, episode, true, random);
        check(merchant.offer.size() == 2 && merchant.offer[0] != merchant.offer[1],
              id + ": two abilities were not offered");

        auto session = sim::GameSession::start(registry, {id, 0, 1, 99});
        if (!session || session->hire_candidates().empty() ||
            session->hire_merchant(session->hire_candidates().front()) != sim::Hiring::Hired)
            continue;
        check(session->offer_ability(0) && session->graduating() == 0,
              id + ": nothing to choose");
        const int before = session->tick();
        session->advance(sim::GameSession::kTickMs);
        check(session->tick() == before, id + ": the clock runs during a choice");

        auto copy = reload(registry, *session);
        check(copy->graduating() == 0, id + ": the choice is not saved");
        const int pick = session->merchants().front().offer.back();
        session->choose_ability(0, pick);
        check(!session->graduating() &&
                  (session->merchants().front().abilities & (1u << pick)),
              id + ": the choice was not taken");
        session->advance(sim::GameSession::kTickMs);
        check(session->tick() > before, id + ": the clock stays stopped");
        return;
    }
    check(false, "no episode to try abilities in");
}

template <class Action>
void expect_error(sim::SaveError::Kind kind, const std::string& what, Action action) {
    try {
        action();
        check(false, what + ": no error");
    } catch (const sim::SaveError& e) {
        check(e.kind() == kind, what + ": wrong kind of error: " + e.what());
    }
}

void test_versions() {
    using Kind = sim::SaveError::Kind;
    const std::vector<sim::SaveUpgrade> upgrades = {
        {1, nullptr},  // breaking
        {2, [](json& d) { d["added"] = 1; }},
        {3, [](json& d) { d["added"] = d["added"].get<int>() + 1; }},
    };
    json document = {{"version", 2}};
    sim::upgrade_save(document, upgrades, 4);
    check(document == json({{"version", 4}, {"added", 2}}), "upgrades do not chain");
    expect_error(Kind::Incompatible, "a breaking change", [&] {
        json old = {{"version", 1}};
        sim::upgrade_save(old, upgrades, 4);
    });
    expect_error(Kind::TooNew, "a later version", [&] {
        sim::decode_save(R"({"format":"opente-save","version":999})");
    });
    expect_error(Kind::Corrupted, "not JSON", [] { sim::decode_save("nonsense"); });
    expect_error(Kind::Corrupted, "not a save", [] { sim::decode_save("{}"); });
}

/// Saving, listing, writing over and deleting, in a folder of its own.
void test_library(const data::DataRegistry& registry) {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / "opente_save_test";
    std::filesystem::remove_all(folder);
    core::FolderSaveStore store(folder);
    core::SaveLibrary library(store);
    auto session = sim::GameSession::start(registry, {registry.episodes().begin()->first, 0, 1, 1});
    if (!session) {
        check(false, "could not start a game");
        return;
    }

    check(library.list().empty(), "a new folder has saves in it");
    check(library.unused_name("Save Game {}") == "Save Game 1", "wrong first name");
    library.save("Save Game 1", *session, {{"zoom", 1}});
    library.save("con", *session, json::object());
    check(library.unused_name("Save Game {}") == "Save Game 2", "wrong second name");
    library.save("save game 1", *session, {{"zoom", 2}});  // writes over
    check(library.list().size() == 2, "writing over made another save");

    const auto found = library.find("SAVE GAME 1");
    check(found && found->info.revision == 2, "the revision did not go up");
    if (found) {
        const sim::SaveDocument document = library.load(found->key);
        check(document.view == json({{"zoom", 2}}), "the view was not kept");
        check(sim::write_state(*sim::read_state(registry, document.state)) ==
                  sim::write_state(*session),
              "the game was not kept");
    }

    store.write("broken", "nonsense");
    const auto broken = library.find("broken");
    check(broken && broken->problem == sim::SaveError::Kind::Corrupted,
          "a damaged save is not listed as one");
    for (const auto& entry : library.list()) library.remove(entry.key);
    check(library.list().empty(), "the saves were not deleted");
    std::filesystem::remove_all(folder);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: save_test <path to game_data>\n";
        return 2;
    }
    const data::DataRegistry registry = data::DataRegistry::load(argv[1]);
    test_versions();
    test_library(registry);
    test_abilities(registry);
    for (const auto& [id, episode] : registry.episodes()) {
        test_episode(registry, id);
        if (failures) break;
    }
    if (failures) return 1;
    std::cout << "All save tests passed.\n";
    return 0;
}
